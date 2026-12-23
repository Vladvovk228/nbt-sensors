CXXFLAGS ?= -std=gnu++98 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined
FAST = -std=gnu++98 -O2 -Wall -Wextra -Werror
CORE = $(wildcard core/*.hpp)
TESTS = telemetry draw screen
B = build

all: test $(B)/replay
test: $(TESTS:%=$(B)/test_%)
	@for t in $^; do ./$$t || exit 1; done
	@python3 tests/test_emulator.py
replay: $(B)/replay $(B)/synthetic.log
	./$(B)/replay $(B)/synthetic.log

# Нужны Node и Playwright
design: $(B)/replay $(B)/synthetic.log
	node design/render.js
assets: $(B)/assets.bin $(B)/test_assets
	./$(B)/test_assets $<
# Кадры, нарисованные кодом для NBT, против макета (нужны Pillow и numpy)
compare: assets $(B)/frame $(B)/replay $(B)/synthetic.log
	@mkdir -p $(B)/ref $(B)/nbt
	node design/render.js $(B)/ref
	./$(B)/frame $(B)/synthetic.log $(B)/assets.bin 180 0 $(B)/nbt/1-cold.png
	./$(B)/frame $(B)/synthetic.log $(B)/assets.bin 735 0 $(B)/nbt/2-ready.png
	./$(B)/frame $(B)/synthetic.log $(B)/assets.bin 800 1 $(B)/nbt/3-temps.png
	./$(B)/frame $(B)/synthetic.log $(B)/assets.bin 725 2 $(B)/nbt/4-sprint.png
	python3 tools/compare.py $(foreach f,1-cold 2-ready 3-temps 4-sprint,$(B)/ref/$(f).png $(B)/nbt/$(f).png)
# Плагин для NBT и проверка с поддельным iDrive (zig 0.15.2: pip install ziglang==0.15.2). Обновляет dist/
plugin: $(B)/assets.bin $(B)/synthetic.log
	python3 native/build.py --test
bench: $(B)/frame $(B)/synthetic.log $(B)/assets.bin
	./$(B)/frame $(B)/synthetic.log $(B)/assets.bin --bench

$(B)/assets.bin: $(wildcard design/*.js) | $(B)
	node design/pack.js $@
$(B)/frame: tools/frame.cpp $(CORE) | $(B)
	$(CXX) $(FAST) $< -o $@
$(B)/replay: tools/replay.cpp $(CORE) | $(B)
	$(CXX) $(CXXFLAGS) $< -o $@
$(B)/test_%: tests/test_%.cpp tests/check.hpp $(CORE) | $(B)
	$(CXX) $(CXXFLAGS) $< -lz -o $@
$(B)/synthetic.log: tools/make_sample.py | $(B)
	python3 tools/make_sample.py > $@
$(B):
	mkdir -p $@
.PHONY: all test replay design assets compare bench plugin
