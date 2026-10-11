# Vermouth VST3

Vermouth VST3 is a VST3-based MIDI synthesizer adapter for
[hoot](http://dmpsoft.s17.xrea.com/hoot). It preserves the public DLL interface
of the original [Vermouth](http://retropc.net/yui/hoot/) while replacing the
legacy TiMidity-style with a JUCE-based VST3 host.

## Features

- Compatible with the eight exported functions of the original `vermouth.dll`
- Hosts VST3 instruments through JUCE 8.0.12
- Selects the VST3 instrument from an INI file
- Optionally displays the plug-in editor
- Supports an initial editor-window position
- Builds as either a 32-bit or 64-bit DLL

VST2 plug-ins are not supported.

## Requirements

### Runtime

- Windows 10 or later
- hoot or another client compatible with the Vermouth DLL API
- A VST3 instrument with the same architecture as `vermouth.dll` and the host
- The Microsoft Visual C++ runtime required by the build

The host application, `vermouth.dll`, and the VST3 instrument must all be either
32-bit or 64-bit. A 32-bit host cannot load a 64-bit DLL or plug-in, and vice
versa.

### Build

- Windows
- Visual Studio 2022 or later with the **Desktop development with C++** workload
- A Windows SDK
- CMake 3.22 or later
- JUCE 8.0.12

FluidSynth and vcpkg are not required.

## Building

Clone JUCE 8.0.12 into `third_party/JUCE`:

```powershell
git clone --depth 1 --branch 8.0.12 https://github.com/juce-framework/JUCE.git third_party/JUCE
```

The JUCE revision used during development was
`29396c22c93392d6738e021b83196283d6e4d850`.

Configure and build the 64-bit DLL:

```powershell
cmake -S . -B build/x64 -A x64
cmake --build build/x64 --config Release --target vermouth --parallel 4
```

The output is:

```text
build/x64/Release/vermouth.dll
```

To build the 32-bit DLL instead:

```powershell
cmake -S . -B build/Win32 -A Win32
cmake --build build/Win32 --config Release --target vermouth --parallel 4
```

The 32-bit output is:

```text
build/Win32/Release/vermouth.dll
```

To use an existing JUCE checkout, pass its path when configuring:

```powershell
cmake -S . -B build/x64 -A x64 -DJUCE_DIR=C:/path/to/JUCE
```

You can also open the solution generated under the build directory in Visual
Studio. Depending on the Visual Studio and CMake versions, the generated file
may be a `.sln` or `.slnx` file. The repository's `vermouth.sln` and
`vermouth.vcxproj` are compatibility entry points that invoke the CMake build.

## Installation and configuration

1. Copy `vermouth.dll` next to `hoot.exe`.
2. Copy `vermouth.ini.example` to `vermouth.ini` in the same directory.
3. Set `Module` to the VST3 instrument you want to load.
4. Configure hoot to use Vermouth as its MIDI output device.

Example configuration:

```ini
[VST3]
Module=%CommonProgramFiles%\VST3\YourInstrument.vst3
Editor=1

[Vermouth]
WindposX=921
WindposY=650
```

The INI file must be in the same directory as the DLL and use the same base
name. For example, `vermouth.dll` reads `vermouth.ini`.

`Module` may be an absolute path or a path relative to the directory containing
the DLL. Environment variables such as `%CommonProgramFiles%` are expanded.
The path may refer to a VST3 bundle directory or a single-file `.vst3` module.

Set `Editor=0` to run without opening the plug-in editor. The default is `1`.
Closing the editor window only hides it; the instrument continues running until
`vermouth_Close` is called.

`WindposX` and `WindposY` specify the initial screen coordinates of the editor
window's upper-left outer corner. Both values must be valid integers. Negative
coordinates are supported for monitors positioned to the left of or above the
primary monitor. If either value is missing or invalid, the window is centered.
The position is not saved automatically.

If an INI file contains Japanese or other non-ASCII characters, save it as
UTF-16 LE with a byte-order mark so that the Windows INI API reads it correctly.

If `Module` is missing or the instrument cannot be loaded, `vermouth_Open`
returns `-1`. Diagnostic messages are sent through `OutputDebugString`.
If a VST3 module contains multiple classes, Vermouth loads the first instrument
class that JUCE can instantiate.

Program changes, control changes, SysEx handling, and other MIDI behavior may
vary depending on the instrument and JUCE's VST3 MIDI mapping.

## Integration tests

The optional integration test builds a small VST3 instrument, loads it through
the DLL, and checks the exported API, initialization failures and reopening,
stereo output, block splitting, 32-bit output scaling, MIDI running status,
SysEx, and editor-window positioning.

```powershell
cmake -S . -B build/x64 -A x64 -DVERMOUTH_BUILD_TESTS=ON
cmake --build build/x64 --config Release --parallel 4
ctest --test-dir build/x64 -C Release --output-on-failure
```

Compatibility with hoot and individual third-party instruments should also be
tested separately.

## License and acknowledgements

This project is derived from the original Vermouth by Yui:

<http://retropc.net/yui/hoot/>

The original project documentation describes the Vermouth code as being
licensed under the BSD 3-Clause License.

This project additionally depends on JUCE. JUCE is available under the AGPLv3
or a commercial JUCE license. Before distributing a build, make sure that your
use and distribution comply with the applicable JUCE license and the licenses
of JUCE's bundled dependencies. See `third_party/JUCE/LICENSE.md` and the other
license files included with JUCE.
