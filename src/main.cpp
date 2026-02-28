/*
 * main.cpp — FireSynth entry point: window, shaders, and render loop
 *
 * This file sets up the OpenGL rendering pipeline for the fire effect:
 *
 *   1. Create a GLFW window with an OpenGL 3.3 core profile context
 *   2. Initialize GLEW for OpenGL extension loading
 *   3. Compile and link the vertex/fragment shaders
 *   4. Configure additive blending for the demoscene glow effect
 *   5. Run the main loop: emit → update → render → swap
 *
 * The shaders are embedded as string literals (R"(...)") to keep the
 * project self-contained — no external shader files to manage.
 *
 * Controls:
 *   ESC — quit
 *   F12 — save screenshot as screenshot.ppm (PPM format)
 */

#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "particle.h"

/* ── Screenshot ───────────────────────────────────────────────────── */

/*
 * Save the current OpenGL framebuffer to a PPM file.
 *
 * PPM (Portable PixMap) is the simplest image format:
 *   Header: "P6\n<width> <height>\n255\n"
 *   Body:   raw RGB bytes, one per channel, row by row
 *
 * OpenGL's glReadPixels reads from bottom-to-top (origin at lower-left),
 * so we write rows in reverse order to produce a top-to-bottom image.
 */
static void save_screenshot(const char *path, int width, int height) {
    std::vector<unsigned char> pixels(width * height * 3);
    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());

    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", width, height);
    for (int y = height - 1; y >= 0; y--)
        fwrite(&pixels[y * width * 3], 1, width * 3, f);
    fclose(f);
    printf("Screenshot saved: %s\n", path);
}

/* ── GLSL Shaders ─────────────────────────────────────────────────── */

/*
 * Vertex shader — positions each particle and sets its point size.
 *
 * Inputs (per-vertex attributes from the VBO):
 *   a_pos        — 2D position in normalized device coordinates [-1, 1]
 *   a_life_ratio — age of the particle (1.0 = just born, 0.0 = dead)
 *   a_size       — point sprite size in pixels
 *
 * The life_ratio is passed to the fragment shader to drive the
 * fire color gradient. gl_PointSize enables variable-size points.
 */
static const char *VERTEX_SHADER = R"(
#version 330 core

layout(location = 0) in vec2 a_pos;
layout(location = 1) in float a_life_ratio;
layout(location = 2) in float a_size;

out float v_life_ratio;

void main() {
    gl_Position = vec4(a_pos, 0.0, 1.0);
    gl_PointSize = a_size;
    v_life_ratio = a_life_ratio;
}
)";

/*
 * Fragment shader — renders each point sprite as a soft glowing circle
 * with a fire color gradient based on particle age.
 *
 * Technique:
 *   1. gl_PointCoord gives the [0,1] coordinate within the point sprite.
 *      We remap to [-1,1] and compute the squared distance from center.
 *      Pixels outside the unit circle are discarded → round particles.
 *
 *   2. A soft edge falloff (1.0 - sqrt(dist)) makes the circle glow
 *      brighter at the center and fade toward the edge.
 *
 *   3. The fire color is a three-band gradient driven by life_ratio (t):
 *        t > 0.7 → white-yellow (bright flame core, just born)
 *        t > 0.4 → orange (middle age)
 *        t ≤ 0.4 → red to dark red (fading, about to die)
 *
 *   4. Alpha uses smoothstep(0, 0.3, t) so particles fade to
 *      transparent as they die, avoiding hard pop-out artifacts.
 *
 * Combined with additive blending (GL_SRC_ALPHA, GL_ONE), overlapping
 * particles accumulate brightness — this creates the characteristic
 * demoscene glow effect where the flame core appears white-hot.
 */
static const char *FRAGMENT_SHADER = R"(
#version 330 core

in float v_life_ratio;
out vec4 frag_color;

void main() {
    /* Map point sprite coordinate to [-1, 1] and compute distance² */
    vec2 coord = gl_PointCoord * 2.0 - 1.0;
    float dist = dot(coord, coord);
    if (dist > 1.0) discard;

    /* Soft radial falloff: bright center, fading edge */
    float soft = 1.0 - sqrt(dist);

    /* Fire color gradient based on particle age */
    float t = v_life_ratio;

    vec3 color;
    if (t > 0.7) {
        float s = (t - 0.7) / 0.3;
        color = mix(vec3(1.0, 0.9, 0.2), vec3(1.0, 1.0, 0.8), s);
    } else if (t > 0.4) {
        float s = (t - 0.4) / 0.3;
        color = mix(vec3(1.0, 0.4, 0.05), vec3(1.0, 0.9, 0.2), s);
    } else {
        float s = t / 0.4;
        color = mix(vec3(0.3, 0.05, 0.0), vec3(1.0, 0.4, 0.05), s);
    }

    /* Fade alpha to zero as the particle dies */
    float alpha = smoothstep(0.0, 0.3, t) * soft;

    frag_color = vec4(color, alpha);
}
)";

/* ── Shader compilation ───────────────────────────────────────────── */

/* Compile a single GLSL shader (vertex or fragment).
 * Prints the compiler error log and exits on failure. */
static GLuint compile_shader(GLenum type, const char *source) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);

    GLint ok;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        fprintf(stderr, "Shader error: %s\n", log);
        exit(1);
    }
    return shader;
}

/* Compile both shaders, link them into a program, and return the handle.
 * The individual shader objects are deleted after linking (the program
 * retains the compiled code). */
static GLuint create_program() {
    GLuint vs = compile_shader(GL_VERTEX_SHADER, VERTEX_SHADER);
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, FRAGMENT_SHADER);

    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);

    GLint ok;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetProgramInfoLog(prog, sizeof(log), nullptr, log);
        fprintf(stderr, "Link error: %s\n", log);
        exit(1);
    }

    glDeleteShader(vs);
    glDeleteShader(fs);
    return prog;
}

/* ── Main ─────────────────────────────────────────────────────────── */

int main() {
    /* Initialize GLFW — the cross-platform window/input library */
    if (!glfwInit()) {
        fprintf(stderr, "Failed to init GLFW\n");
        return 1;
    }

    /* Request an OpenGL 3.3 core profile context.
     * Core profile disables deprecated fixed-function pipeline features
     * and requires all rendering through shaders. */
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);

    GLFWwindow *window = glfwCreateWindow(800, 600, "FireSynth", nullptr, nullptr);
    if (!window) {
        fprintf(stderr, "Failed to create window\n");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);  /* VSync: limit to monitor refresh rate */

    /* Initialize GLEW — loads OpenGL function pointers.
     * glewExperimental is needed for core profile contexts. */
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) {
        fprintf(stderr, "Failed to init GLEW\n");
        return 1;
    }

    /* OpenGL state configuration */
    glEnable(GL_PROGRAM_POINT_SIZE);  /* Allow vertex shader to set gl_PointSize */
    glEnable(GL_BLEND);

    /* Additive blending: the classic demoscene technique.
     * Instead of alpha-blending (src over dst), we ADD the source color
     * to the destination. Where many particles overlap, their colors
     * accumulate toward white — creating the bright flame core effect.
     *   result = src_alpha * src_color + 1 * dst_color */
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);

    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);  /* Black background */

    /* Compile shaders and initialize the particle system */
    GLuint program = create_program();

    ParticleSystem fire;
    fire.init(program);

    float last_time = (float)glfwGetTime();

    /* ── Render loop ─────────────────────────────────────────────── */
    while (!glfwWindowShouldClose(window)) {
        /* Delta time: time elapsed since last frame.
         * Used for frame-rate-independent physics. */
        float now = (float)glfwGetTime();
        float dt = now - last_time;
        last_time = now;

        /* Clamp delta to prevent physics explosion if the app
         * was paused (e.g., window dragged, breakpoint hit) */
        if (dt > 0.1f) dt = 0.1f;

        /* Input handling */
        if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
            glfwSetWindowShouldClose(window, GLFW_TRUE);

        if (glfwGetKey(window, GLFW_KEY_F12) == GLFW_PRESS)
            save_screenshot("screenshot.ppm", 800, 600);

        /* Simulation: spawn ~50 new particles per frame, then update */
        fire.emit(50);
        fire.update(dt);

        /* Render: clear screen and draw all particles */
        glClear(GL_COLOR_BUFFER_BIT);
        fire.render();

        /* Swap front/back buffers and poll window events */
        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    /* Cleanup */
    glDeleteProgram(program);
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
