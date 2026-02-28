# FireSynth

A demoscene-style fire particle engine in C++ and OpenGL.

![FireSynth screenshot](screenshot.png)

## About

FireSynth is a re-creation of a fire demo I originally wrote in high school in the early 2000s. The goal of this project was to practice C++ and modern OpenGL by reimplementing the particle-based fire effect with today's tools.

The program is approximately 23 KB compiled — small enough to fit the demoscene spirit.

## How it works

A particle system spawns thousands of point sprites from a source at the bottom of the screen. Each particle rises with random velocity, drifts sideways with turbulence, and fades from white-yellow (flame core) through orange to dark red as it dies.

Key techniques:

- **Gaussian velocity distribution**: most particles move slowly, forming a dense base; a few shoot up fast, creating tall flame tips
- **Additive blending** (`GL_SRC_ALPHA, GL_ONE`): overlapping particles produce a bright glow, typical of demoscene effects
- **Soft point sprites**: the fragment shader renders each particle as a smooth circle with edge falloff
- **Fire color gradient**: white → yellow → orange → red → transparent, driven by particle age in the shader
- **Convective turbulence**: random lateral drift simulates air currents around the flame

## Building

```bash
# Dependencies (Debian/Ubuntu)
sudo apt install libglfw3-dev libglew-dev libglm-dev

make
```

## Running

```bash
make run
```

- **ESC** — quit
- **F12** — save screenshot (`screenshot.ppm`)

## Project structure

```
FireSynth/
├── Makefile
├── README.md
├── screenshot.png
└── src/
    ├── main.cpp           Window, shaders, render loop
    ├── particle.h         Particle struct and system class
    └── particle.cpp       Spawn, physics, rendering
```

## Author

**Loïc Guillois** — [github.com/loicguillois](https://github.com/loicguillois)

## License

MIT
