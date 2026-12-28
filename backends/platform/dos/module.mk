MODULE := backends/platform/dos

ifdef DOS_SDL
# --backend=sdl: SDL3 does video, input and PCM output (backends/platform/sdl/dos); the rest comes from here
MODULE_OBJS := \
	dos-files.o \
	dos-memory.o \
	dos-mousecheck.o \
	dos-opl.o \
	dos-testing.o

# A last -lm, so the float functions all come from libm, not libstdc++'s stubs (multiple definition of tanf)
LIBS += -lm
else
MODULE_OBJS := \
	dos.o \
	dos-files.o \
	dos-memory.o \
	dos-mousecheck.o \
	dos-opl.o \
	dos-testing.o
endif

# Failed allocations end the program with a message (dos-memory.cpp)
LDFLAGS += -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc

# Plug-ins: the export table made by dos.mk, linked ahead of the libraries so what it names is taken from them;
# and the program's side of OPENMPT.DXE (libopenmpt as a module of its own, dos.mk)
ifdef DYNAMIC_MODULES
MODULE_OBJS += dos-exports.o dos-openmpt.o
endif

# The local web server's sockets, over the Watt-32 TCP/IP library
ifdef USE_SDL_NET
MODULE_OBJS += dos-net.o

# Watt-32's headers (socket.h, netdb.h, ...), ahead of the compiler's own, for this file only
backends/platform/dos/dos-net.o: CXXFLAGS += $(WATT32_CFLAGS)

# The address comes from the stack (SDLNet_ResolveIP() in dos-net.cpp), not POSIX ioctls DJGPP lacks
backends/networking/sdl_net/localwebserver.o: CPPFLAGS += -UPOSIX
endif

# We don't use rules.mk but rather manually update OBJS and MODULE_DIRS.
MODULE_OBJS := $(addprefix $(MODULE)/, $(MODULE_OBJS))
OBJS := $(MODULE_OBJS) $(OBJS)
MODULE_DIRS += $(sort $(dir $(MODULE_OBJS)))

