# obfuscator-samples
Windows x86_64 programs, ranging from "Hello, World!" to more complex ones, each with
its source code, a clean build, and builds protected by different obfuscators.

> [!CAUTION]
> The samples are not password protected and may trigger false positives in antivirus software. Cloning this repo on a machine with corporate EDR is not recommended, unless you want to test how fast your company's incident response team is.

This repository uses Git LFS. Make sure the LFS hooks are installed before cloning:
```
git lfs install
git clone https://github.com/SamuelTulach/obfuscator-samples.git
```
The LFS files are hosted on a free tier with usage limits, so cloning may fail if they are exceeded. If it does, use the [releases](https://github.com/SamuelTulach/obfuscator-samples/releases) instead. 

The release archives have the password `currywurst`.

## Obfuscators
More information is in each subdirectory.

- **CodeVirtualizer 4.0.1**
- **VMProtect 3.7.2, 3.12.0**
- **Enigma Protector 8.20**
- OLLVM 4.0.1
- Alcatraz
- es3n1n/obfuscator
- Perses
- xVMP (LLVM 8)
- binprotect
