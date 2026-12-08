PiStorm3D test programs (not for merging): BGRATest, NPOTMap, DLQuads.
Build each like the other PiStorm3D tests, against the MiniGL 29.1 SDK headers and link library:
  m68k-amigaos-gcc -std=gnu99 -noixemul -m68020 -m68881 -O2 -Wall -Wno-pointer-sign -Wno-unused-function \
    -I$MGLSDK/minigl-shared-library/include -I$P96 bgratest.c -L$MGLSDK/lib -lminigl -lm -lamiga -o BGRATest
