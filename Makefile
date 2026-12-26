CXXFLAGS ?= -std=gnu++98 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined
FAST = -std=gnu++98 -O2 -Wall -Wextra -Werror
CORE = $(wildcard core/*.hpp)
TESTS = telemetry draw screen
B = build

all: test $(B)/replay
test: $(TESTS:%=$(B)/test_%) $(B)/test_loader
	@for t in $(TESTS:%=$(B)/test_%); do ./$$t || exit 1; done
	@python3 tests/test_emulator.py
	@python3 tests/test_car.py
	@python3 tests/test_installer.py
	@python3 tests/test_remote.py
	@python3 tests/test_tyres.py
	@python3 tests/test_gearbox.py
	@python3 tests/test_sensors.py
	@./$(B)/test_loader
replay: $(B)/replay $(B)/synthetic.log
	./$(B)/replay $(B)/synthetic.log

# Ресурсы с открытым шрифтом. Рисунки: Node и Playwright, шрифт: Pillow
assets: $(B)/assets.bin $(B)/test_assets
	python3 tests/test_fonts.py
	./$(B)/test_assets $<
# Картинки экранов для README, нарисованные кодом для NBT
SHOT = ./$(B)/frame $(B)/synthetic.log $(B)/assets.bin
screens: $(B)/frame $(B)/synthetic.log $(B)/assets.bin
	@mkdir -p design/screens
	$(SHOT) 180 0 design/screens/1-cold.png
	$(SHOT) 735 0 design/screens/2-ready.png
	$(SHOT) 800 1 design/screens/3-temps.png
	$(SHOT) 735 2 design/screens/4-sprint.png
# Плагин для NBT и проверка с поддельным iDrive (zig 0.15.2: pip install ziglang==0.15.2). Обновляет dist/
plugin: $(B)/assets.bin $(B)/synthetic.log
	python3 native/build.py --test
bench: $(B)/frame $(B)/synthetic.log $(B)/assets.bin
	./$(B)/frame $(B)/synthetic.log $(B)/assets.bin --bench

$(B)/art.bin: design/art.js | $(B)
	node design/art.js $@
$(B)/assets.bin: $(B)/art.bin tools/fonts.py design/fonts/OpenSans-NBT.ttf
	python3 tools/fonts.py $(B)/art.bin design/fonts/OpenSans-NBT.ttf $@
$(B)/frame: tools/frame.cpp $(CORE) | $(B)
	$(CXX) $(FAST) $< -o $@
$(B)/replay: tools/replay.cpp $(CORE) | $(B)
	$(CXX) $(CXXFLAGS) $< -o $@
$(B)/test_%: tests/test_%.cpp tests/check.hpp $(CORE) | $(B)
	$(CXX) $(CXXFLAGS) $< -lz -o $@
LD = $(CURDIR)/$(B)/loader
$(B)/test_loader: tests/test_loader.c native/loader.c | $(B)
	@mkdir -p $(LD)
	for s in a b; do printf 'static char s[]="'$$s'"; static void*c(void*d,const char*n,const void*p,const void*q){return s;} struct{unsigned short a,b;const char*n,*v;void*(*c)(void*,const char*,const void*,const void*);void(*d)(void*);}pluginAppInfo={1,0,"","",c,0};' | $(CC) -w -shared -fPIC -x c - -o $(LD)/main_$$s.so; done
	$(CC) -std=gnu99 -g -Wall -Wextra -Werror -fsanitize=address,undefined -DROOT='"$(LD)"' $< -ldl -o $@
$(B)/synthetic.log: tools/make_sample.py | $(B)
	python3 tools/make_sample.py > $@
$(B):
	mkdir -p $@
.PHONY: all test replay assets screens bench plugin
