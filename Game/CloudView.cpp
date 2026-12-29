#include "Render.h"
#include <stdexcept>
namespace tide {
void Render::CloudDome::createVolume(const std::vector<uint8_t>& voxels) {
    glActiveTexture(GL_TEXTURE1);
    glGenTextures(1, &volume);
    glBindTexture(GL_TEXTURE_3D, volume);
    glTexImage3D(GL_TEXTURE_3D, 0, GL_R8, cloudResolution, cloudResolution, cloudResolution, 0, GL_RED,
                 GL_UNSIGNED_BYTE, voxels.data());
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glGenerateMipmap(GL_TEXTURE_3D);
    glActiveTexture(GL_TEXTURE0);
}
void Render::CloudDome::release() {
    if (target)
        glDeleteFramebuffers(1, &target);
    if (image)
        glDeleteTextures(1, &image);
    image = target = 0;
    cache = {};
}
bool Render::CloudDome::update(const Weather& w, V light, double time, int quality, GLuint triangle,
                               const TargetBuffer& dst) {
    seen = glfwGetTime();
    // Do not thrash allocation when automatic quality moves up and down.
    int n = std::max(cache.side, quality == 2 ? 768 : quality ? 576 : 384);
    if (n != cache.side) {
        release();
        glActiveTexture(GL_TEXTURE5);
        image = texture(GL_RG8, GL_UNSIGNED_BYTE, GL_RG, n, n * 2, nullptr, false, false);
        glGenFramebuffers(1, &target);
        glBindFramebuffer(GL_FRAMEBUFFER, target);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, image, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("Incomplete Earth cloud field");
    }
    auto job = cache.advance(n, w, light, time);
    if (job.rows) {
        auto& frame = cache.image[job.layer];
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_3D, volume);
        sample(5, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, target);
        glViewport(0, n * job.layer + job.from, n, job.rows);
        program.use();
        program.set("sun", frame.sun);
        program.set("slice", 1.f / n, float(job.layer));
        program.atmosphere(frame.field);
        glBindVertexArray(triangle);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        dst.bind();
    }
    // On the surface skyC is free. The same slot is rebound for other
    // worlds and for the black-hole sea reflection atlas.
    sample(5, image);
    return job.rows > 0;
}
void Render::CloudDome::bind(const Program& p, const Weather& w) const {
    if (!image || w.visible <= 0.)
        return;
    int i = cache.current;
    auto warp = [&](const char* name, int layer) {
        V v = cache.image[layer].shift(w);
        glUniform4f(p.get(name), float(v.x), float(v.y), float(v.z), layer * .5f);
    };
    warp("skyWarp", i);
    if (cache.transition > 0.)
        warp("skyNext", 1 - i);
    p.set("skyMix", float(smooth(cache.transition)), .5f / cache.side);
}
} // namespace tide
