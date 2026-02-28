# FireSynth — Demoscene fire particle engine
#
# Dependencies: libglfw3-dev libglew-dev libglm-dev
# Install: sudo apt install libglfw3-dev libglew-dev libglm-dev

CXX      = g++
CXXFLAGS = -std=c++17 -Os -Wall -Wextra -Isrc -fno-exceptions -fno-rtti \
           -ffunction-sections -fdata-sections
LDFLAGS  = -lGL -lGLEW -lglfw -Wl,--gc-sections -s

BUILD    = build
TARGET   = firesynth

SRCS = src/main.cpp src/particle.cpp
OBJS = $(patsubst src/%.cpp,$(BUILD)/%.o,$(SRCS))

.PHONY: all clean run

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) -o $@ $^ $(LDFLAGS)

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/%.o: src/%.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) -c -o $@ $<

run: $(TARGET)
	./$(TARGET)

clean:
	rm -rf $(BUILD) $(TARGET)
