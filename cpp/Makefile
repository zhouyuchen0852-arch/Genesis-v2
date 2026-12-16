CXX := g++
UI := native/third_party/imgui
CPPFLAGS := -Inative -I$(UI) -I$(UI)/backends -DUNICODE -D_UNICODE -DNOMINMAX
CXXFLAGS := -std=c++17 -O2 -ffp-contract=off -Wall -Wextra -MMD -MP
LDFLAGS := -static -s -municode -Wl,--stack,16777216
CORE := bin/math.o bin/engine.o bin/atlas.o
GRAVITY := bin/dynamics.o bin/orbit_io.o
IMGUI := $(addprefix bin/,imgui.o imgui_draw.o imgui_tables.o imgui_widgets.o imgui_stdlib.o imgui_impl_win32.o imgui_impl_dx11.o)

.PHONY: all test ui
all: bin/Genesis.exe bin/genesis-check.exe bin/genesis-evolve.exe
ui: $(IMGUI)
test: bin/genesis-test.exe bin/gravity-test.exe
	bin/genesis-test.exe
	bin/gravity-test.exe

bin/Genesis.exe: $(CORE) $(IMGUI) $(GRAVITY) bin/orbit_view.o bin/desktop.o bin/window.o
	$(CXX) $(LDFLAGS) -mwindows $^ -o $@ -ld3d11 -ld3dcompiler -ldxgi -ldwmapi -lgdi32 -lcomdlg32 -limm32
bin/genesis-check.exe: $(CORE) bin/check.o
	$(CXX) $(LDFLAGS) $^ -o $@
bin/genesis-evolve.exe: $(GRAVITY) bin/math.o bin/engine.o bin/evolve.o
	$(CXX) $(LDFLAGS) $^ -o $@
bin/gravity-test.exe: $(GRAVITY) bin/math.o bin/engine.o bin/gravity_test.o
	$(CXX) -static -s $^ -o $@
bin/genesis-test.exe: $(CORE) bin/test.o
	$(CXX) -static -s $^ -o $@

vpath %.cpp native native/tests $(UI) $(UI)/backends
bin/%.o: %.cpp | bin
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@
bin:
	mkdir bin

-include $(wildcard bin/*.d)
