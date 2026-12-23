CXXFLAGS ?= -std=gnu++98 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined
CORE = core/telemetry.hpp core/trip.hpp core/tyres.hpp

all: test build/replay
test: build/test_telemetry
	./build/test_telemetry
replay: build/replay build/synthetic.log
	./build/replay build/synthetic.log
design: build/replay build/synthetic.log
	node design/render.js
build/replay: tools/replay.cpp $(CORE)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $< -o $@
build/test_telemetry: tests/test_telemetry.cpp $(CORE)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $< -o $@
build/synthetic.log: tools/make_sample.py
	@mkdir -p build
	python3 tools/make_sample.py > $@
.PHONY: all test replay design
