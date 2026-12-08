PiStorm3D test programs (not for merging): BGRATest, NPOTMap, DLQuads, BorderTest, UnitsTest, CubeTest.
Build each like the other PiStorm3D tests, against the MiniGL 29.1 SDK headers and link library:
  m68k-amigaos-gcc -std=gnu99 -noixemul -m68020 -m68881 -O2 -Wall -Wno-pointer-sign -Wno-unused-function \
    -I$MGLSDK/minigl-shared-library/include -I$P96 bgratest.c -L$MGLSDK/lib -lminigl -lm -lamiga -o BGRATest

p3d31.c needs the minigl 31.0 SDK (buffer and framebuffer objects), linked with its dispatch import library:
  m68k-amigaos-gcc -std=gnu99 -noixemul -m68020 -m68881 -O2 -Wall -Wno-pointer-sign -Wno-unused-function \
    -I<31.0 SDK>/minigl-shared-library/include -I<P96 include> p3d31.c -L<31.0 SDK>/lib -lminigl_dispatch -lm -lamiga -o P3D31
dlstate.c and bordertest.c build like bgratest.c.
bordertest.c builds like bgratest.c (BorderTest). Built against this repo's 31.x minigl-shared-library/include and
its import library instead (like p3d31.c), it also has CASE=colour: a border colour of its own through
glTexParameterfv/iv and the glGetTexParameter* queries, dispatch slots 233-236 (BorderTest31).
unitstest.c builds like bgratest.c (UnitsTest): four texture units and GL_ARB_texture_env_combine/_dot3/
_crossbar (the extended draw, minigl 31.x); CASE ext|units|combine|board|lit|fogat|old.
cubetest.c builds like bgratest.c (CubeTest): GL_ARB_texture_cube_map and texgen per unit (GL_REFLECTION_MAP,
GL_NORMAL_MAP, GL_R) through the extended draw (minigl 31.x); CASE ext|cube|faces|mip|sub|unit1|refl|array|ball|
matrix|old|glu|incomp. Built like BorderTest31 (this repo's 31.x include and libminigl_dispatch.a) it also has
CASE=param, the cube map's parameters read back through glGetTexParameter* (CubeTest31; needs stage A's library).
