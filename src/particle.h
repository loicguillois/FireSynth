/*
 * particle.h — Particle system for fire simulation
 *
 * This header defines the core data structures for a GPU-accelerated
 * particle engine that simulates fire. The system manages up to 5000
 * particles, each with position, velocity, lifetime, and size.
 *
 * Rendering uses OpenGL 3.3 core profile with GL_POINTS: each
 * particle is a single point sprite whose color and transparency
 * are computed in the fragment shader based on its age.
 *
 * The velocity distribution uses Gaussian (normal) random numbers
 * so that most particles move slowly (forming a dense flame base)
 * while a few shoot up fast (creating tall flame tips). This gives
 * a natural-looking fire shape without any physics simulation.
 */

#ifndef PARTICLE_H
#define PARTICLE_H

#include <GL/glew.h>
#include <glm/glm.hpp>
#include <vector>
#include <random>

/* A single fire particle.
 *
 * Each particle is born at the flame source with random velocity
 * and lifetime, then rises, drifts, and fades until it dies.
 * The shader uses life/max_life to compute the fire color gradient. */
struct Particle {
    glm::vec2 pos;       /* Current position in normalized device coords [-1, 1] */
    glm::vec2 vel;       /* Velocity: x = lateral drift, y = upward speed */
    float life;          /* Remaining lifetime in seconds (decreases to 0) */
    float max_life;      /* Initial lifetime (used to compute age ratio) */
    float size;          /* Point sprite size in pixels */
};

/* The particle system: manages spawning, physics, and GPU rendering.
 *
 * Usage:
 *   ParticleSystem fire;
 *   fire.init(shader_program);
 *   // each frame:
 *   fire.emit(50);          // spawn new particles
 *   fire.update(dt);        // advance physics
 *   fire.render();          // draw to screen
 */
class ParticleSystem {
public:
    ParticleSystem();
    ~ParticleSystem();

    /* Create the VAO/VBO for GPU rendering. Must be called after
     * OpenGL context creation and shader compilation. */
    void init(GLuint shader_program);

    /* Spawn new particles at the flame source (bottom center). */
    void emit(int count);

    /* Advance particle physics: movement, turbulence, aging.
     * Dead particles (life <= 0) are removed. */
    void update(float dt);

    /* Upload particle data to the GPU and draw as point sprites. */
    void render();

private:
    static const int MAX_PARTICLES = 5000;

    std::vector<Particle> particles_;
    GLuint vao_, vbo_;        /* Vertex Array Object and Vertex Buffer Object */
    GLuint shader_;           /* Shader program handle */
    GLint loc_pos_, loc_life_ratio_, loc_size_;  /* Attribute locations */

    /* Random number generators.
     *
     * Gaussian (normal) distributions are used for velocities and lifetime
     * to create a natural flame shape: most particles cluster near the mean,
     * with occasional outliers that shoot up fast or drift far sideways. */
    std::mt19937 rng_;                                /* Mersenne Twister PRNG */
    std::uniform_real_distribution<float> dist_x_;    /* Spawn X offset: uniform */
    std::normal_distribution<float> dist_vy_;         /* Upward speed: Gaussian */
    std::normal_distribution<float> dist_vx_;         /* Lateral drift: Gaussian */
    std::normal_distribution<float> dist_life_;       /* Lifetime: Gaussian */
    std::uniform_real_distribution<float> dist_size_; /* Point size: uniform */
    std::normal_distribution<float> dist_turb_;       /* Per-frame turbulence: Gaussian */

    /* Per-vertex data uploaded to the GPU each frame.
     * Packed tightly for efficient VBO updates. */
    struct ParticleVertex {
        float x, y;          /* Position */
        float life_ratio;    /* age = life / max_life (1.0 = new, 0.0 = dead) */
        float size;          /* Point sprite size in pixels */
    };
};

#endif
