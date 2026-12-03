CXX      ?= clang++
CXXFLAGS ?= -std=c++17 -O3 -flto -Wall -Wextra -fPIC

CORE_SRCS = ../Plugin/Source/S950/Engine.cpp ../Plugin/Source/S950/Voice.cpp
LIB_SRCS  = S950Headless.cpp $(CORE_SRCS)

HDRS      = S950Headless.h AudioMetrics.h InputStage.h TimeStretch.h WavIO.h MiniJson.h

.PHONY: all test clean

all: libs950_headless.dylib s950_render s950_test

libs950_headless.dylib: $(LIB_SRCS) $(HDRS)
	$(CXX) $(CXXFLAGS) -dynamiclib -o $@ $(LIB_SRCS)

s950_render: main.cpp $(LIB_SRCS) $(HDRS)
	$(CXX) $(CXXFLAGS) -o $@ main.cpp $(LIB_SRCS)

s950_test: test_headless.cpp $(LIB_SRCS) $(HDRS)
	$(CXX) $(CXXFLAGS) -o $@ test_headless.cpp $(LIB_SRCS)

test: s950_test
	./s950_test

clean:
	rm -f libs950_headless.dylib s950_render s950_test
