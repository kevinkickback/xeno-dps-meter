The unmodified hooks.cpp, hooks.h, abi.h and log.h are from Duck912/xcde-ns2-recomp,
commit 27403b72675140b34f3cfb677200f8852ee01529, under GPL-3.0-or-later.
Paths: third_party/fefw-recomp/runtime/src/core/hooks.cpp and runtime/include/nxrt/.

https://github.com/Duck912/xcde-ns2-recomp/tree/27403b72675140b34f3cfb677200f8852ee01529/third_party/fefw-recomp/runtime

Xeno Combat Tools compiles this registry into its linked adapter. Preprocessor
aliases rename only its three dispatch definitions to avoid colliding with the
forwarding wrappers. The stock DLL registry is always called first; it is not
replaced or modified. The GPL license is included at the package root.
