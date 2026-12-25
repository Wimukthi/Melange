// tests/ai_fix_circuits.h - circuits that are broken, each in its own way, with an answer that a real AI gave (its words
// shortened): for test_ai_fix.cpp, and as files for ai_try.
#pragma once

namespace aitest {
struct Broken {
    const char* what;       ///< how
    const char* says;       ///< the person's words; "" when Melange sees the problem itself
    const char* answer;     ///< the repair's lines
    const char* ohm;
};
inline const Broken kBroken[] = {
    { "noGround", "", "GROUND V1.b", R"(Melange 2
title Half-wave rectifier
description The diode passes only the positive half-cycles to the load R1.
dt 2e-06
div 5e-04
part V1 V 0 0 1 amplitude=5 freq=500 offset=0 wave=1
part D1 D 8 -4 0 is=2.5e-09 n=1
part R1 R 16 0 1 value=1000
probe P1 20 -2 0
wire 0 -2 0 -4
wire 0 -4 6 -4
wire 10 -4 16 -4
wire 16 -4 16 -2
wire 16 -2 20 -2
wire 0 2 0 4
wire 0 4 16 4
wire 16 4 16 2
end
)" },
    { "floating", "", "CONNECT R1.b to C1.a", R"(Melange 2
title RC charging
description A square wave charges and discharges the capacitor through the resistor.
dt 1e-05
div 0.002
part V1 V 0 0 1 amplitude=5 duty=0.5 freq=100 offset=5 wave=2
part R1 R 6 -8 0 value=1000
part C1 C 12 0 1 value=4.7e-06
ground GND1 0 4 0
ground GND2 12 4 0
probe P1 16 -2 0
wire 0 -2 0 -8
wire 0 -8 4 -8
wire 12 -2 16 -2
wire 0 2 0 4
wire 12 2 12 4
end
)" },
    { "sourceLoop", "", "INSERT R 1 at V2.a", R"(Melange 2
title Lamp on a battery
description A 12 V battery and a 9 V battery feed the lamp R1.
dt 1e-05
div 0.002
part V1 V 0 0 1 offset=12 wave=0
part V2 V 8 0 1 offset=9 wave=0
part R1 R 16 0 1 value=100
ground GND1 8 6 0
probe P1 20 -4 0
wire 0 -2 0 -4
wire 0 -4 20 -4
wire 8 -4 8 -2
wire 16 -4 16 -2
wire 0 2 0 4
wire 0 4 16 4
wire 8 2 8 4
wire 16 2 16 4
wire 8 4 8 6
end
)" },
    { "wrongValue", "The output is far too small", "SET R2 value = 20k", R"(Melange 2
title Inverting amplifier
description The op-amp inverts and doubles the input.
dt 2e-06
div 0.001
part V1 V 0 2 1 amplitude=1 freq=1000 offset=0 wave=1
part R1 R 6 0 0 value=10000
part R2 R 15 -4 0 value=20
part U1 OpAmp 16 0 0
ground GND1 13 4 0
ground GND2 0 6 0
probe P1 23 0 0
wire 0 0 4 0
wire 8 0 13 0
wire 13 0 13 -1
wire 13 1 13 4
wire 0 4 0 6
wire 19 0 23 0
wire 13 -4 13 -1
wire 17 -4 19 -4
wire 19 -4 19 0
end
)" },
    { "reversedDiode", "", "SWAP D2", R"(Melange 2
title Bridge rectifier
description Four diodes steer both half-cycles through the load R1.
dt 2e-06
div 0.002
part V1 V 0 0 1 amplitude=12 duty=0.5 freq=50 offset=0 wave=1
part D1 D 8 -4 3 is=1e-08
part D2 D 16 -4 1 is=1e-08
part D3 D 8 4 3 is=1e-08
part D4 D 16 4 3 is=1e-08
part R1 R 24 0 1 value=100
ground GND1 12 10 0
probe P1 28 -2 0
wire 0 -2 8 -2
wire 8 -2 8 2
wire 0 2 0 7
wire 0 7 18 7
wire 18 7 18 -2
wire 18 -2 16 -2
wire 16 -2 16 2
wire 8 -6 8 -8
wire 16 -6 16 -8
wire 8 -8 24 -8
wire 24 -8 24 -2
wire 24 -2 28 -2
wire 8 6 8 8
wire 16 6 16 8
wire 8 8 24 8
wire 24 8 24 2
wire 12 8 12 10
end
)" },
    { "noBias", "The output is much too small", "ADD R 47k between V1.a and Q1.base", R"(Melange 2
title Common-emitter amplifier
description Q1 amplifies the small input signal, the probe shows the enlarged output.
dt 2e-06
div 0.005
part V1 V 30 0 1 amplitude=0 duty=0.5 freq=1000 offset=12 wave=0
part V2 V -5 1 1 amplitude=0.02 duty=0.5 freq=1000 offset=0 wave=1
part C1 C -1 -3 0 value=1e-06
part R2 R 6 2 1 value=22000
part Q1 NPN 16 0 0 beta=200
part R3 R 17 -5 1 value=1500
part R4 R 17 5 1 value=1000
part C3 C 13 5 1 value=1e-04
part C2 C 20 -2 0 value=1e-06
part R5 R 24 2 1 value=10000
ground GND1 10 10 0
probe P1 23 -4 0
wire 17 -8 30 -8
wire 30 -8 30 -2
wire 30 2 30 8
wire -5 8 30 8
wire 10 8 10 10
wire -5 -1 -5 -3
wire -5 -3 -3 -3
wire 1 -3 14 -3
wire 6 0 6 -3
wire 6 4 6 8
wire 14 -3 14 0
wire -5 3 -5 8
wire 17 -7 17 -8
wire 17 -3 17 -2
wire 17 3 17 2
wire 17 7 17 8
wire 13 3 13 2
wire 13 2 17 2
wire 13 7 13 8
wire 17 -2 18 -2
wire 22 -2 24 -2
wire 24 -2 24 0
wire 24 4 24 8
wire 23 -2 23 -4
end
)" },
    { "noFeedback", "The output jumps between -15 V and 15 V", "ADD R 20k between U1.out and U1.in-", R"(Melange 2
title Inverting amplifier
description The op-amp inverts and doubles the input.
dt 2e-06
div 0.001
part V1 V 0 2 1 amplitude=1 freq=1000 offset=0 wave=1
part R1 R 6 0 0 value=10000
part U1 OpAmp 16 0 0
ground GND1 13 4 0
ground GND2 0 6 0
probe P1 23 0 0
wire 0 0 4 0
wire 8 0 13 0
wire 13 0 13 -1
wire 13 1 13 4
wire 0 4 0 6
wire 19 0 23 0
end
)" },
    { "overRating", "", "SET R1 value = 330", R"(Melange 2
title LED on 5 V
description The red LED lights up.
dt 1e-05
div 0.002
real on
part V1 V 0 0 1 offset=5 wave=0
part R1 R 6 -5 1 value=33 model=Metal\sfilm\s1/4\sW
part D1 D 6 1 1 is=7.01e-18 n=2 rs=3 cjo=3e-11 m=0.4 vj=0.7 tt=5e-08 bv=5 ibv=1e-05 model=LED-RED
ground GND1 6 10 0
probe P1 10 -2 0
probe P2 14 -4 0 of=D1
wire 0 -2 0 -8
wire 0 -8 6 -8
wire 0 2 0 8
wire 0 8 6 8
wire 6 8 6 10
wire 6 -8 6 -7
wire 6 -3 6 -1
wire 6 -2 10 -2
wire 6 3 6 8
end
)" },
    { "noResistor", "", "INSERT R 330 at D1.anode", R"(Melange 2
title LED on 5 V
description The red LED lights up.
dt 1e-05
div 0.002
real on
part V1 V 0 0 1 offset=5 wave=0
part D1 D 6 1 1 is=7.01e-18 n=2 rs=3 cjo=3e-11 m=0.4 vj=0.7 tt=5e-08 bv=5 ibv=1e-05 model=LED-RED
ground GND1 6 10 0
probe P1 10 -2 0
probe P2 14 -4 0 of=D1
wire 0 -2 0 -8
wire 0 -8 6 -8
wire 0 2 0 8
wire 0 8 6 8
wire 6 8 6 10
wire 6 -8 6 -3
wire 6 -3 6 -1
wire 6 -2 10 -2
wire 6 3 6 8
end
)" },
    { "deadSwitch", "The LED does not light", "SET R2 value = 4.7k", R"(Melange 2
title LED switch
description Q1 switches the red LED on and off twice a second; the LED should get about 10 mA.
dt 1e-04
div 0.2
part V1 V 0 0 1 offset=9 wave=0
part V2 V 14 6 1 amplitude=2.5 duty=0.5 freq=2 offset=2.5 wave=2
part R2 R 20 2 0 value=4700000
part Q1 NPN 26 2 0 beta=200
part D1 D 27 -4 1 is=7.01e-18 n=2 rs=3 model=LED-RED
part R1 R 27 -10 1 value=680
ground GND1 0 4 0
ground GND2 14 10 0
ground GND3 27 6 0
probe P1 31 -2 0
probe P2 34 -8 0 of=D1
wire 0 -2 0 -14
wire 0 -14 27 -14
wire 27 -14 27 -12
wire 27 -8 27 -6
wire 27 -2 27 0
wire 27 -2 31 -2
wire 0 2 0 4
wire 14 8 14 10
wire 14 4 14 2
wire 14 2 18 2
wire 22 2 24 2
wire 27 4 27 6
end
)" },
    { "twoFaults", "", "CONNECT D1.cathode to R1.a\nGROUND V1.b", R"(Melange 2
title Half-wave rectifier
description The diode passes only the positive half-cycles to the load R1.
dt 2e-06
div 5e-04
part V1 V 0 0 1 amplitude=5 freq=500 offset=0 wave=1
part D1 D 8 -4 0 is=2.5e-09 n=1
part R1 R 16 0 1 value=1000
probe P1 20 -2 0
wire 0 -2 0 -4
wire 0 -4 6 -4
wire 10 -4 16 -4
wire 16 -2 20 -2
wire 0 2 0 4
wire 0 4 16 4
wire 16 4 16 2
end
)" },
};
}  // namespace aitest
