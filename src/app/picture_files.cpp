// src/app/picture_files.cpp - a picture (picture.h) as SVG and as PDF.
#include <cctype>
#include <cstdio>
#include <fstream>
#include <map>

#include "app_internal.h"
#include "picture.h"
#include "render_internal.h"   // wide()

namespace ohm {

namespace {

std::string n2(double v) {
    char b[400];
    std::snprintf(b, sizeof b, "%.2f", v);
    std::string s = b;
    while (s.back() == '0') s.pop_back();
    if (s.back() == '.') s.pop_back();
    return s == "-0" ? "0" : s;
}

std::string pt(const PicPt& p) { return n2(p.x) + " " + n2(p.y); }

std::string hex(uint32_t c) {
    char b[16];
    std::snprintf(b, sizeof b, "#%06X", static_cast<unsigned>(c & 0xFFFFFFu));
    return b;
}

/// The three colour parts, 0 to 1.
std::string rgb(uint32_t c) {
    char b[48];
    std::snprintf(b, sizeof b, "%.3f %.3f %.3f", ((c >> 16) & 0xFF) / 255.0, ((c >> 8) & 0xFF) / 255.0, (c & 0xFF) / 255.0);
    return b;
}

std::string xml(const std::string& s) {
    std::string out;
    for (const char c : s) {
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (static_cast<unsigned char>(c) >= 32) out += c;
    }
    return out;
}

std::string clipKey(const Rc& c) { return n2(c.x0) + " " + n2(c.y0) + " " + n2(c.w()) + " " + n2(c.h()); }

/// Text in the encoding of a PDF's standard fonts; what that cannot say becomes a question mark.
std::string latin(const std::wstring& s) {
    std::string out;
    for (const wchar_t c : s) {
        if (c == 0x2126 || c == 0x3A9) out += "Ohm";
        else if (c == 0x3BC) out += '\xB5';
        else if (c == 0x2026) out += "...";
        else if (c == L'(' || c == L')' || c == L'\\') (out += '\\') += static_cast<char>(c);
        else if (c < 32) out += ' ';
        else out += c < 256 ? static_cast<char>(c) : '?';
    }
    return out;
}

}  // namespace

std::string pictureSvg(const Picture& p) {
    const std::string size = "width=\"" + n2(p.w) + "\" height=\"" + n2(p.h) + "\"";
    std::string out = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<svg xmlns=\"http://www.w3.org/2000/svg\" " + size + " viewBox=\"0 0 " + n2(p.w) + " " + n2(p.h) +
                      "\">\n<title>" + xml(p.title) + "</title>\n";
    std::map<std::string, int> clips;
    for (const PicShape& s : p.shapes)
        if (s.clipped && clips.emplace(clipKey(s.clip), static_cast<int>(clips.size()) + 1).second)
            out += "<clipPath id=\"c" + std::to_string(clips.size()) + "\"><rect x=\"" + n2(s.clip.x0) + "\" y=\"" + n2(s.clip.y0) + "\" width=\"" + n2(s.clip.w()) +
                   "\" height=\"" + n2(s.clip.h()) + "\"/></clipPath>\n";
    out += "<rect " + size + " fill=\"" + hex(p.background) + "\"/>\n";
    int in = 0;
    for (const PicShape& s : p.shapes) {
        const int clip = s.clipped ? clips[clipKey(s.clip)] : 0;
        if (clip != in) {
            if (in != 0) out += "</g>\n";
            if (clip != 0) out += "<g clip-path=\"url(#c" + std::to_string(clip) + ")\">\n";
            in = clip;
        }
        out += "<path d=\"";
        size_t k = 0;
        for (const char op : s.ops) {
            out += op;
            const int n = op == 'Z' ? 0 : op == 'C' ? 3 : 1;
            for (int i = 0; i < n; ++i) out += (i != 0 ? " " : "") + pt(s.pts[k++]);
        }
        const std::string kind = s.fill ? "fill" : "stroke";
        out += "\" " + kind + "=\"" + hex(s.colour) + "\"";
        if (s.colour >> 24 != 255) out += " " + kind + "-opacity=\"" + n2((s.colour >> 24) / 255.0) + "\"";
        if (s.fill) {
            if (s.evenOdd) out += " fill-rule=\"evenodd\"";
        } else {
            out += " fill=\"none\" stroke-width=\"" + n2(s.width) + "\" stroke-linejoin=\"round\"";
            if (s.roundCaps) out += " stroke-linecap=\"round\"";
            if (!s.dash.empty()) {
                out += " stroke-dasharray=\"";
                for (size_t i = 0; i < s.dash.size(); ++i) out += (i != 0 ? " " : "") + n2(s.dash[i]);
                out += "\"";
            }
        }
        out += "/>\n";
    }
    if (in != 0) out += "</g>\n";
    return out + "</svg>\n";
}

std::string picturePdf(const Picture& p) {
    const double k = 0.75;   // a device-independent pixel is 1/96 inch, a point 1/72
    std::string c = "0.75 0 0 -0.75 0 " + n2(p.h * k) + " cm\n1 j\n" + rgb(p.background) + " rg 0 0 " + n2(p.w) + " " + n2(p.h) + " re f\n";
    std::map<int, int> alphas;   // how opaque, and the name of that state
    std::string in;
    for (const PicShape& s : p.shapes) {
        const std::string clip = s.clipped ? clipKey(s.clip) : std::string();
        if (clip != in) {
            if (!in.empty()) c += "Q\n";
            if (!clip.empty()) c += "q " + clip + " re W n\n";
            in = clip;
        }
        const int a = static_cast<int>(s.colour >> 24);
        const bool own = a != 255 || !s.dash.empty() || s.roundCaps;
        if (own) c += "q ";
        if (a != 255) c += "/A" + std::to_string(alphas.emplace(a, static_cast<int>(alphas.size()) + 1).first->second) + " gs ";
        c += rgb(s.colour) + (s.fill ? " rg" : " RG " + n2(s.width) + " w");
        if (s.roundCaps) c += " 1 J";
        if (!s.dash.empty()) {
            c += " [";
            for (const float d : s.dash) c += n2(d) + " ";
            c += "] 0 d";
        }
        c += "\n";
        size_t at = 0;
        for (const char op : s.ops) {
            if (op == 'Z') {
                c += "h\n";
                continue;
            }
            for (int i = op == 'C' ? 3 : 1; i > 0; --i) c += pt(s.pts[at++]) + " ";
            c += op == 'M' ? "m\n" : op == 'L' ? "l\n" : "c\n";
        }
        c += s.fill ? (s.evenOdd ? "f*" : "f") : "S";
        c += own ? " Q\n" : "\n";
    }
    if (!in.empty()) c += "Q\n";
    if (!p.texts.empty()) {
        c += "BT 3 Tr\n";   // unseen
        for (const PicText& t : p.texts) c += "/F1 " + n2(t.size) + " Tf 1 0 0 -1 " + pt({ t.x, t.y }) + " Tm (" + latin(t.text) + ") Tj\n";
        c += "ET\n";
    }

    std::string states;
    for (const auto& [a, name] : alphas) states += "/A" + std::to_string(name) + " << /ca " + n2(a / 255.0) + " /CA " + n2(a / 255.0) + " >> ";
    std::string title = "FEFF";
    for (const wchar_t w : wide(p.title)) {
        char b[16];
        std::snprintf(b, sizeof b, "%04X", static_cast<unsigned>(w) & 0xFFFFu);
        title += b;
    }
    const std::string objects[] = {
        "<< /Type /Catalog /Pages 2 0 R >>",
        "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
        "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 " + n2(p.w * k) + " " + n2(p.h * k) + "] /Contents 4 0 R /Resources << /Font << /F1 5 0 R >> /ExtGState << " + states + ">> >> >>",
        "<< /Length " + std::to_string(c.size()) + " >>\nstream\n" + c + "\nendstream",
        "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>",
        "<< /Title <" + title + "> /Producer (Melange) >>",
    };
    std::string out = "%PDF-1.4\n%\xE2\xE3\xCF\xD3\n", table;
    int number = 0;
    for (const std::string& o : objects) {
        char b[40];
        std::snprintf(b, sizeof b, "%010zu 00000 n \n", out.size());
        table += b;
        out += std::to_string(++number) + " 0 obj\n" + o + "\nendobj\n";
    }
    const size_t xref = out.size();
    const std::string count = std::to_string(number + 1);
    return out + "xref\n0 " + count + "\n0000000000 65535 f \n" + table + "trailer\n<< /Size " + count + " /Root 1 0 R /Info 6 0 R >>\nstartxref\n" + std::to_string(xref) + "\n%%EOF\n";
}

std::string writePicture(const Picture& p, const std::string& path) {
    std::string end = path.size() > 4 ? path.substr(path.size() - 4) : std::string();
    for (char& ch : end) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    if (end != ".svg" && end != ".pdf") return "A picture's name ends with .svg or .pdf";
    const std::string text = end == ".svg" ? pictureSvg(p) : picturePdf(p);
    std::ofstream out(fromUtf8(path), std::ios::binary | std::ios::trunc);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    out.close();
    return out.good() ? std::string() : "Cannot write " + path;
}

}  // namespace ohm
