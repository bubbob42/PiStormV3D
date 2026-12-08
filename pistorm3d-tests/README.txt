PiStorm3D test programs (not for merging): BGRATest, NPOTMap, DLQuads, BorderTest.
Build each like the other PiStorm3D tests, against the MiniGL 29.1 SDK headers and link library:
  m68k-amigaos-gcc -std=gnu99 -noixemul -m68020 -m68881 -O2 -Wall -Wno-pointer-sign -Wno-unused-function \
    -I$MGLSDK/minigl-shared-library/include -I$P96 bgratest.c -L$MGLSDK/lib -lminigl -lm -lamiga -o BGRATest

p3d31.c needs the minigl 31.0 SDK (buffer and framebuffer objects), linked with its dispatch import library:
  m68k-amigaos-gcc -std=gnu99 -noixemul -m68020 -m68881 -O2 -Wall -Wno-pointer-sign -Wno-unused-function \
    -I<31.0 SDK>/minigl-shared-library/include -I<P96 include> p3d31.c -L<31.0 SDK>/lib -lminigl_dispatch -lm -lamiga -o P3D31
dlstate.c and bordertest.c build like bgratest.c.
