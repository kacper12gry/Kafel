#!/usr/bin/env python3
"""Rozmiar tablic gamma CRTC każdej karty (libdrm przez ctypes) – czy sterownik pozwala na światło nocne."""
import ctypes, os, glob
drm = ctypes.CDLL("libdrm.so.2")
class Res(ctypes.Structure):
    _fields_=[("count_fbs",ctypes.c_int),("fbs",ctypes.POINTER(ctypes.c_uint32)),("count_crtcs",ctypes.c_int),("crtcs",ctypes.POINTER(ctypes.c_uint32)),
              ("count_connectors",ctypes.c_int),("connectors",ctypes.POINTER(ctypes.c_uint32)),("count_encoders",ctypes.c_int),("encoders",ctypes.POINTER(ctypes.c_uint32)),
              ("min_width",ctypes.c_uint32),("max_width",ctypes.c_uint32),("min_height",ctypes.c_uint32),("max_height",ctypes.c_uint32)]
class Crtc(ctypes.Structure):
    _fields_=[("crtc_id",ctypes.c_uint32),("buffer_id",ctypes.c_uint32),("x",ctypes.c_uint32),("y",ctypes.c_uint32),("width",ctypes.c_uint32),("height",ctypes.c_uint32),
              ("mode_valid",ctypes.c_int),("mode",ctypes.c_char*68),("gamma_size",ctypes.c_int)]
drm.drmModeGetResources.restype=ctypes.POINTER(Res)
drm.drmModeGetCrtc.restype=ctypes.POINTER(Crtc)
for card in sorted(glob.glob("/dev/dri/card*")):
    fd=os.open(card, os.O_RDWR)
    r=drm.drmModeGetResources(fd)
    if not r: print(card,"brak zasobów"); continue
    for i in range(r.contents.count_crtcs):
        c=drm.drmModeGetCrtc(fd, r.contents.crtcs[i])
        print(card, "crtc", c.contents.crtc_id, "gamma_size", c.contents.gamma_size)
