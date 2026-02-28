/*
 * particle.cpp — Fire particle system implementation
 *
 * This file implements the three phases of particle simulation:
 *
 *   1. EMIT:   Spawn new particles at the flame source with random
 *              properties drawn from Gaussian distributions.
 *
 *   2. UPDATE: Advance physics each frame — move particles upward,
 *              apply lateral turbulence (simulating air convection),
 *              and age them. Remove dead particles.
 *
 *   3. RENDER: Pack alive particles into a vertex buffer and draw
 *              them as GL_POINTS. The fragment shader handles color.
 *
 * The Gaussian velocity distribution is the key to a realistic fire:
 *   - Mean upward speed is low (0.6) → dense, slow-moving base
 *   - Standard deviation (0.25) allows some particles to reach 1.0-1.5
 *   - These fast outliers create the tall flame tips and flying sparks
 *   - The bell curve naturally produces the tapered flame shape
 */

#include "particle.h"
#include <algorithm>

ParticleSystem::ParticleSystem()
    : vao_(0), vbo_(0), shader_(0)
    , rng_(std::random_device{}())
    /* Gaussian distributions: normal(mean, standard_deviation)
     *
     * Upward velocity:  mean=0.6, sigma=0.25
     *   ~68% of particles have vy in [0.35, 0.85] (slow, dense base)
     *   ~5% exceed 1.1 (fast flames reaching high)
     *
     * Lateral velocity: mean=0.0, sigma=0.1
     *   Centered, with slight random drift left or right
     *
     * Lifetime: mean=1.5s, sigma=0.5
     *   Most live 1-2 seconds; fast particles that go higher also
     *   tend to get longer lifetimes from independent sampling */
    , dist_x_(-0.05f, 0.05f)
    , dist_vy_(0.6f, 0.25f)
    , dist_vx_(0.0f, 0.1f)
    , dist_life_(1.5f, 0.5f)
    , dist_size_(4.0f, 10.0f)
    , dist_turb_(0.0f, 0.3f)
{
    particles_.reserve(MAX_PARTICLES);
}

ParticleSystem::~ParticleSystem() {
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
}

/*
 * Set up the OpenGL vertex buffer for particle rendering.
 *
 * We use a single VBO with a dynamic draw hint (GL_DYNAMIC_DRAW)
 * because the particle data changes every frame. The VAO stores
 * the vertex attribute layout so we only configure it once:
 *
 *   Attribute 0: vec2 position    (x, y in NDC)
 *   Attribute 1: float life_ratio (age for shader color lookup)
 *   Attribute 2: float size       (gl_PointSize in pixels)
 */
void ParticleSystem::init(GLuint shader_program) {
    shader_ = shader_program;

    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);

    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);

    /* Pre-allocate GPU memory for the maximum number of particles.
     * We upload only the active count each frame with glBufferSubData. */
    glBufferData(GL_ARRAY_BUFFER,
                 MAX_PARTICLES * sizeof(ParticleVertex),
                 nullptr, GL_DYNAMIC_DRAW);

    /* Attribute 0: position (vec2) */
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE,
                          sizeof(ParticleVertex),
                          (void *)offsetof(ParticleVertex, x));

    /* Attribute 1: life_ratio (float) — drives the color gradient */
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE,
                          sizeof(ParticleVertex),
                          (void *)offsetof(ParticleVertex, life_ratio));

    /* Attribute 2: size (float) — sets gl_PointSize per particle */
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE,
                          sizeof(ParticleVertex),
                          (void *)offsetof(ParticleVertex, size));

    glBindVertexArray(0);
}

/*
 * Spawn new particles at the flame source.
 *
 * The source is at the bottom-center of the screen (y = -0.8 in NDC)
 * with a small horizontal spread (±0.05). Each particle gets random
 * velocity, lifetime, and size from the configured distributions.
 *
 * Clamping ensures no particle goes downward (vy >= 0.15) and no
 * lifetime is negative (life >= 0.3), which can happen with Gaussian
 * distributions that have no hard bounds.
 */
void ParticleSystem::emit(int count) {
    for (int i = 0; i < count; i++) {
        if ((int)particles_.size() >= MAX_PARTICLES)
            break;

        Particle p;
        p.pos = glm::vec2(dist_x_(rng_), -0.8f);
        float vy = std::max(0.15f, dist_vy_(rng_));
        p.vel = glm::vec2(dist_vx_(rng_), vy);
        p.max_life = std::max(0.3f, dist_life_(rng_));
        p.life = p.max_life;
        p.size = dist_size_(rng_);
        particles_.push_back(p);
    }
}

/*
 * Advance particle physics by one time step.
 *
 * For each particle:
 *   - Move by velocity × dt (Euler integration)
 *   - Add random lateral turbulence to simulate convective air currents
 *   - Slowly decelerate upward velocity (× 0.99 per frame) to simulate
 *     hot air losing momentum as it cools
 *   - Decrease remaining lifetime
 *
 * Dead particles (life <= 0) are removed using the erase-remove idiom,
 * which is efficient for contiguous vectors.
 */
void ParticleSystem::update(float dt) {
    for (auto &p : particles_) {
        p.pos += p.vel * dt;
        p.vel.x += dist_turb_(rng_) * dt;
        p.vel.y *= 0.99f;
        p.life -= dt;
    }

    particles_.erase(
        std::remove_if(particles_.begin(), particles_.end(),
                        [](const Particle &p) { return p.life <= 0.0f; }),
        particles_.end());
}

/*
 * Upload particle data to the GPU and draw as point sprites.
 *
 * Each frame we build a tightly-packed array of ParticleVertex structs
 * from the alive particles and upload it to the VBO with glBufferSubData
 * (faster than glBufferData since the buffer is pre-allocated).
 *
 * The draw call is a single glDrawArrays(GL_POINTS, ...) — the vertex
 * shader sets gl_PointSize per particle, and the fragment shader renders
 * each point as a soft circle with the fire color gradient.
 */
void ParticleSystem::render() {
    if (particles_.empty()) return;

    int count = (int)particles_.size();

    /* Build vertex data for the GPU */
    std::vector<ParticleVertex> vertices(count);
    for (int i = 0; i < count; i++) {
        vertices[i].x = particles_[i].pos.x;
        vertices[i].y = particles_[i].pos.y;
        vertices[i].life_ratio = particles_[i].life / particles_[i].max_life;
        vertices[i].size = particles_[i].size;
    }

    /* Upload to the pre-allocated VBO */
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferSubData(GL_ARRAY_BUFFER, 0,
                    count * sizeof(ParticleVertex),
                    vertices.data());

    /* Draw all particles in a single draw call */
    glUseProgram(shader_);
    glBindVertexArray(vao_);
    glDrawArrays(GL_POINTS, 0, count);
    glBindVertexArray(0);
}
