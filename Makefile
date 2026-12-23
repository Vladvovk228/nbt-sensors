CXXFLAGS ?= -std=gnu++98 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined

all: test build/replay
test: build/test_telemetry
	./build/test_telemetry
replay: build/replay
	./build/replay samples/synthetic.log
build/replay: tools/replay.cpp core/telemetry.hpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $< -o $@
build/test_telemetry: tests/test_telemetry.cpp core/telemetry.hpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $< -o $@
.PHONY: all test replay
