CXX      ?= clang++
CXXFLAGS ?= -std=c++17 -O3 -flto -Wall -Wextra -fPIC

# A shared library is linked with -dynamiclib on macOS and -shared elsewhere. The file name stays
# the same on both, because the Python helpers load it by name.
SHLIB_FLAG = $(if $(filter Darwin,$(shell uname -s)),-dynamiclib,-shared)

CORE_SRCS  = ../Plugin/Source/S950/Engine.cpp ../Plugin/Source/S950/Voice.cpp
DISK_SRCS  = ../Plugin/Source/S950/Disk.cpp ../Plugin/Source/S950/Hfe.cpp ../Plugin/Source/S1000/Disk.cpp
LIB_SRCS   = S950Headless.cpp $(CORE_SRCS)

HDRS       = S950Headless.h ProgramLoader.h AudioMetrics.h InputStage.h TimeStretch.h WavIO.h MiniJson.h

.PHONY: all test clean

all: libs950_headless.dylib s950_render s950_disk_inspect s1000_disk_inspect s950_test

libs950_headless.dylib: $(LIB_SRCS) $(HDRS)
	$(CXX) $(CXXFLAGS) $(SHLIB_FLAG) -o $@ $(LIB_SRCS) $(LDLIBS)

s950_render: main.cpp $(LIB_SRCS) $(HDRS)
	$(CXX) $(CXXFLAGS) -o $@ main.cpp $(LIB_SRCS) $(LDLIBS)

s950_disk_inspect: disk_inspect.cpp $(DISK_SRCS) $(CORE_SRCS) $(HDRS)
	$(CXX) $(CXXFLAGS) -o $@ disk_inspect.cpp $(DISK_SRCS) $(CORE_SRCS) $(LDLIBS)

s1000_disk_inspect: s1000_disk_inspect.cpp $(DISK_SRCS) $(CORE_SRCS) $(HDRS)
	$(CXX) $(CXXFLAGS) -o $@ s1000_disk_inspect.cpp $(DISK_SRCS) $(CORE_SRCS) $(LDLIBS)

s950_test: test_headless.cpp $(LIB_SRCS) $(DISK_SRCS) $(HDRS)
	$(CXX) $(CXXFLAGS) -o $@ test_headless.cpp $(LIB_SRCS) $(DISK_SRCS) $(LDLIBS)

test: s950_test
	./s950_test

clean:
	rm -f libs950_headless.dylib s950_render s950_disk_inspect s1000_disk_inspect s950_test
