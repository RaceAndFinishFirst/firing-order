// =============================================================================
//  FIRING ORDER  -  a physically based engine sound simulator in pure C++17
//  SPDX-License-Identifier: MIT
// =============================================================================
//
//  There are no audio samples and no third-party libraries in here. Every sound
//  is the by-product of a small engine simulation that runs 96,000 times a second:
//
//    * each cylinder has a real volume, pressure, temperature and gas mass
//    * valves / ports open by crank angle and let gas flow through them
//    * fuel burns over a range of crank angle, which pushes the piston
//    * pressure waves travel along headers, collectors, mufflers and tailpipes,
//      reflect at every joint, and steepen into the "rasp" of a loud exhaust
//    * the crankshaft, clutch, gearbox and car are what set the RPM
//
//  So the V8 burble comes from the firing order, the boxer rumble from unequal
//  headers, and the lumpy idle from exhaust gas diluting the next charge.
//
//  BUILD
//    Linux     g++ -O2 -std=c++17 firing-order.cpp -o firing-order -pthread -ldl
//    macOS     clang++ -O2 -std=c++17 firing-order.cpp -o firing-order -framework AudioToolbox
//    Windows   cl /O2 /std:c++17 /EHsc /utf-8 firing-order.cpp           (Visual Studio)
//              g++ -O2 -std=c++17 firing-order.cpp -o firing-order.exe -static -lwinmm   (MinGW)
//    (always build with optimisation on; a debug build may be too slow for live audio)
//
//  RUN
//    firing-order                              interactive, live sound
//    firing-order --list                       list the engines
//    firing-order --render 3 out.wav 30        render engine 3 to a WAV, 30 seconds
//    firing-order --render-all folder 30       render every engine
//
//    firing-order --test                       check every engine on this computer
//
//  ADD YOUR OWN ENGINE: see makeEngines(), section 5. Loudness is set automatically.
// =============================================================================

#if defined(_WIN32)
  #ifndef NOMINMAX
  #define NOMINMAX
  #endif
  #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
  #include <mmsystem.h>
  #ifdef _MSC_VER
    #pragma comment(lib, "winmm.lib")
    #pragma comment(lib, "user32.lib")
  #endif
#else
  #include <dlfcn.h>
  #include <fcntl.h>
  #include <signal.h>
  #include <termios.h>
  #include <unistd.h>
  #if defined(__APPLE__)
    #include <AudioToolbox/AudioToolbox.h>
  #endif
#endif
#if defined(__SSE2__) || defined(_M_X64)
  #include <xmmintrin.h>
  #define HAS_SSE 1
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// Internal implementation modules. The single translation unit preserves the documented direct build.
#include <iostream>
#include <fstream>
#include <sstream>
#include <set>
#include <cerrno>

#include "src/dsp.hpp"
#include "src/pipes.hpp"
#include "src/engine_spec.hpp"
#include "src/engine.hpp"
#include "src/presets.hpp"
#include "src/profiles.hpp"
#include "src/studio.hpp"
#include "src/auto_driver.hpp"
#include "src/wav.hpp"
#include "src/diagnostics.hpp"
#include "src/audio.hpp"
#include "src/terminal.hpp"
#include "src/interactive.hpp"
#include "src/control.hpp"
#include "src/cli.hpp"
