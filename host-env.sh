# MW2SW2 host build env: clang 21 + the no-sudo devroot (X11-XCB/Wayland dev headers).
export CLANG_DIR=/usr/lib/llvm-21/bin
export DEVROOT=$HOME/tools/devroot
export PATH=$CLANG_DIR:$DEVROOT/usr/bin:$PATH
export CPATH=$DEVROOT/usr/include${CPATH:+:$CPATH}
export LIBRARY_PATH=$DEVROOT/usr/lib/x86_64-linux-gnu${LIBRARY_PATH:+:$LIBRARY_PATH}
export PKG_CONFIG_PATH=$DEVROOT/usr/lib/x86_64-linux-gnu/pkgconfig:$DEVROOT/usr/share/pkgconfig
