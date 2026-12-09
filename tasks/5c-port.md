Phase 0, task 5c: the schematic and the app on part types.  Check: `cmd /c check.cmd sch`, then `logic`, `ui`, `app`, and at the end `all`.

Read SPEC.md, src/core/circuit.h, src/core/schematic.h, src/app/editor.h, src/app/ui.h (all fixed), tests/test_schematic.cpp, tests/test_app.cpp and tests/test_ui.cpp. Read each once, in full.
The core is finished and read-only (tasks 5a and 5b). `Kind` and the fixed fields of Component (value, wave, ic, closed, is ...) are gone: a part is a type name and a map of parameters, and the table of partTypes() describes every type.
Nothing changes for the person using the program: the same window, the same fields with the same labels, the same keys, the same pictures. Only the code underneath changes.

Do these in order; after each, build what the check of that step builds and keep it green before going on.

1. Schematic (check `sch`): sch_file.cpp writes "Melange 2": a part line is `part ID TYPE X Y ROT name=value name=value ...` with every entry of comp.params, in the map's order, numbers with std::to_chars (shortest round trip).
   Loading checks the type with findType, each name against the type's ParamDefs, each value is a finite number, and the result with checkComponent; errors carry the line number.
   "Melange 1" and "OhmBench 1" files: the old part line has every old field in this order: `part id kind x y rot value ic closed is n beta betaR vth kp gain vmax vmin wave offset amplitude freq phase duty` (the old kind names are the type names); keep exactly those fields that the type has as parameters: R C L value; C L ic; V I wave (dc=0 sine=1 square=2 triangle=3), offset, amplitude, freq, phase (the old phaseDeg), duty; D is n; NPN PNP is beta betaR; NMOS vth kp; OpAmp gain vmax vmin; Switch closed.
   sch_net.cpp copies type and params into the Circuit. sch_layout.h/.cpp: comp(id, type, ...) takes a type name. The examples set parameters with set() and setWave(); they must behave exactly as before.
2. Editor (check `logic`): editor_edit.cpp place(what, type, ...): every ParamDef of the type written into params with its default, then a V or I becomes a sine of amplitude 1 (as before); the id from TypeInfo::idPrefix.
   editor_fields.cpp becomes generic: fields() = "id", then each ParamDef in table order whose onlyIf holds; text = formatValue(value * display) for numbers, choices[index] for Choice and Flag; Field::choice for Choice and Flag.
   setField: "id" as before; Choice/Flag: "" steps to the next option, an option name (any case) or its index selects it; numbers: parseValue, divide by display, keep the untouched-text rule (text equal to the shown text changes nothing), then checkComponent on a copy decides; the error is a short sentence ("Duty must be between 0 and 100 %" style: label, the rule in words, in display units).
   stepField by the ParamDef's Wheel (E12, 10 %, Add wheelStep, Next). toggleSwitch flips "closed". The engine's update() is unchanged in meaning.
3. App and drawing (check `ui`, then `app`): ui.h placeKind and Button::kind are type names; the palette is built from partTypes() in table order with the same keys as before (R C L V I D N P M O S; G ground, T probe, W wire).
   symbols.h becomes SymbolSpec::type (a std::string) instead of kind; symbols.cpp chooses the drawing by type name. The label beside a part: TypeInfo::mainParam formatted with its unit when it is set; sources and the others keep the labels they have today.
   Every other use of Kind in src/app moves to type names. app.h, ui.h, editor.h and engine.h are fixed.
4. `cmd /c check.cmd all` passes; look at the screenshots that `app` writes (tools/shots.py says where): they must look exactly as before.

The tests are right. Finished means: `cmd /c check.cmd all` passes without warnings, no file mentions Kind, and every comment in the fixed headers is true of your code.
