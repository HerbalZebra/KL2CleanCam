#!/bin/sh
# Builds KL2CleanCam.asi with clang + lld (no Windows SDK needed).
llvm-dlltool -m i386 -d kernel32.def -l kernel32.lib -k
clang --target=i686-pc-windows-msvc -O2 -ffreestanding -fno-builtin -fno-stack-protector -mno-sse -c KL2CleanCam.c -o KL2CleanCam.obj
lld-link /dll /entry:DllMain /nodefaultlib /subsystem:windows /safeseh:no /machine:x86 /out:KL2CleanCam.asi KL2CleanCam.obj kernel32.lib
