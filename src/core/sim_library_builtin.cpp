// src/core/sim_library_builtin.cpp - the library that comes with Melange (library.h).  The diode and transistor
// models carry the usual published parameters of each part.  The op-amps are Melange's own macromodel, set from
// datasheet figures: open-loop gain, gain-bandwidth, slew rate, output resistance, output swing and supply current.
#include "library.h"

namespace ohm {
namespace {

const char* const kText = R"(* Melange built-in library
* --- Diodes
.model 1N4148 D(IS=2.52n N=1.752 RS=0.568 CJO=4p M=0.4 VJ=0.75 TT=20n BV=100 IBV=100u)
.model 1N4007 D(IS=7n N=1.8 RS=0.034 CJO=10p M=0.33 VJ=0.7 TT=4.3u BV=1000 IBV=5u)
.model 1N5819 D(IS=31.7u N=1.373 RS=0.051 CJO=110p M=0.35 VJ=0.35 EG=0.69 XTI=2 BV=40 IBV=1m)
.model BZX55C5V1 D(IS=2.5n N=1.5 RS=7 CJO=150p M=0.33 VJ=0.75 BV=5.1 IBV=5m)
* --- Bipolar transistors
.model 2N3904 NPN(IS=6.734f XTI=3 EG=1.11 VAF=74.03 BF=416.4 NE=1.259 ISE=6.734f IKF=66.78m XTB=1.5 BR=0.7371
+ NC=2 ISC=0 IKR=0 RC=1 CJC=3.638p MJC=0.3085 VJC=0.75 FC=0.5 CJE=4.493p MJE=0.2593 VJE=0.75 TR=239.5n TF=301.2p
+ ITF=0.4 VTF=4 XTF=2 RB=10)
.model 2N3906 PNP(IS=1.41f XTI=3 EG=1.11 VAF=18.7 BF=180.7 NE=1.5 ISE=0 IKF=80m XTB=1.5 BR=4.977 NC=2 ISC=0
+ IKR=0 RC=2.5 CJC=9.728p MJC=0.5776 VJC=0.75 FC=0.5 CJE=8.063p MJE=0.3677 VJE=0.75 TR=33.42n TF=179.3p ITF=0.4
+ VTF=4 XTF=6 RB=10)
.model BC547B NPN(IS=7.05f NF=1 BF=375 VAF=63 IKF=80m ISE=68f NE=1.58 BR=1.6 NR=1 VAR=20 IKR=30m ISC=10f NC=1.2
+ RB=10 RE=0.66 RC=0.8 CJE=11.5p VJE=0.6 MJE=0.33 CJC=5.25p VJC=0.57 MJC=0.31 TF=410p TR=10n XTF=40 VTF=10 ITF=1.5)
.model BC557B PNP(IS=6.7f NF=1 BF=290 VAF=45 IKF=80m ISE=10f NE=1.6 BR=7 NR=1 VAR=10 IKR=30m ISC=10f NC=1.2
+ RB=10 RE=0.66 RC=1 CJE=13p VJE=0.6 MJE=0.33 CJC=8p VJC=0.5 MJC=0.33 TF=600p TR=10n XTF=10 VTF=10 ITF=0.5)
* --- MOSFETs (level 1: the switching behaviour of the part, W and L folded into KP)
.model 2N7000 NMOS(LEVEL=1 VTO=2.1 KP=0.08 LAMBDA=0.01 RD=0.4 RS=0.1 CBD=35p CGSO=60p CGDO=10p IS=1e-14)
.model BS250 PMOS(LEVEL=1 VTO=-2.5 KP=0.01 LAMBDA=0.01 RD=1 RS=0.5 CBD=40p CGSO=50p CGDO=10p IS=1e-14)
* --- JFETs
.model J310 NJF(VTO=-3 BETA=3.3m LAMBDA=0.02 RD=1 RS=1 CGS=5p CGD=2.5p IS=1e-14)
.model 2N5457 NJF(VTO=-1.5 BETA=1.3m LAMBDA=0.003 RD=1 RS=1 CGS=4.5p CGD=1.5p IS=1e-14)
* --- Op-amps: pins in+ in- V+ V- out
.subckt TL072 inp inn vcc vee out params: aol=200k gbw=3meg sr=13meg rout=100 vdroph=1.5 vdropl=1.5 iq=1.4m
.param cc=10p gm={6.2831853*gbw*cc} imax={sr*cc}
Rin inp inn 1t
Cin inp inn 3p
Bmid mid 0 V={(v(vcc)+v(vee))/2}
Bg mid n1 I={imax*tanh(gm*v(inp,inn)/imax)}
R1 n1 mid {aol/gm}
C1 n1 mid {cc}
Bclamp n1 mid I={1m*(max(v(n1)-v(vcc),0)+min(v(n1)-v(vee),0))}
Bo o2 0 V={max(min(v(n1),v(vcc)-vdroph),v(vee)+vdropl)}
Ro o2 out {rout}
Iq vcc vee {iq}
.ends TL072
.subckt NE5532 inp inn vcc vee out params: aol=100k gbw=10meg sr=9meg rout=30 vdroph=1 vdropl=1 iq=4m
.param cc=10p gm={6.2831853*gbw*cc} imax={sr*cc}
Rin inp inn 300k
Cin inp inn 3p
Bmid mid 0 V={(v(vcc)+v(vee))/2}
Bg mid n1 I={imax*tanh(gm*v(inp,inn)/imax)}
R1 n1 mid {aol/gm}
C1 n1 mid {cc}
Bclamp n1 mid I={1m*(max(v(n1)-v(vcc),0)+min(v(n1)-v(vee),0))}
Bo o2 0 V={max(min(v(n1),v(vcc)-vdroph),v(vee)+vdropl)}
Ro o2 out {rout}
Iq vcc vee {iq}
.ends NE5532
.subckt LM358 inp inn vcc vee out params: aol=100k gbw=1meg sr=0.3meg rout=50 vdroph=1.5 vdropl=5m iq=0.35m
.param cc=10p gm={6.2831853*gbw*cc} imax={sr*cc}
Rin inp inn 10meg
Cin inp inn 3p
Bmid mid 0 V={(v(vcc)+v(vee))/2}
Bg mid n1 I={imax*tanh(gm*v(inp,inn)/imax)}
R1 n1 mid {aol/gm}
C1 n1 mid {cc}
Bclamp n1 mid I={1m*(max(v(n1)-v(vcc),0)+min(v(n1)-v(vee),0))}
Bo o2 0 V={max(min(v(n1),v(vcc)-vdroph),v(vee)+vdropl)}
Ro o2 out {rout}
Iq vcc vee {iq}
.ends LM358
)";

}  // namespace

const Library& builtinLibrary() {
    static const Library lib = readLibrary(kText);
    return lib;
}

}  // namespace ohm
