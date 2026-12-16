#pragma once

#include <algorithm>
#include <numeric>
#include "scene.h"
#include "box.h"
#include "cone.h"
#include "cylinder.h"
#include "sphere.h"
#include "torus.h"
#include "triangle.h"
#include "directionalLight.h"
#include "pointLight.h"
#include "sphereLight.h"
#include "spotLight.h"

namespace Ray
{
class GpuTracer
{
    using Point = Util::Point3D;
    using Bounds = Util::BoundingBox3D;
    using Info = Shape::ShapeProcessingInfo;
    struct Vec4 { float x, y, z, w; };
    struct Node { Vec4 low, high; };
    struct Primitive { Vec4 centerType, sizeMaterial, rows[3], normals[3]; };
    struct Surface {
        Vec4 ambient, diffuse, specular, emission, transmission;
        int offset, width, height, pattern;
    };
    struct Lamp { Vec4 ambient, diffuse, specular, position, direction, attenuation; };
    static_assert(sizeof(Primitive)==128 && sizeof(Node)==32 && sizeof(Surface)==96 && sizeof(Lamp)==96);
    enum { SphereId, CylinderId, BoxId, ConeId, TorusId, TriangleId };
    GLuint program = 0, buffers[5] = {}, texture = 0, framebuffer = 0;
    int width = 0, height = 0;
    bool animated = false, ready = false, areaLights = false;
    GLint64 maxBufferBytes = 0;
    std::vector<Primitive> primitives;
    std::vector<Bounds> bounds;
    std::vector<int> order;
    std::vector<Node> nodes;
    std::vector<Surface> surfaces;
    std::unordered_map<const Material *, int> materialIds;
    std::vector<Image::Pixel32> pixels;

    static Vec4 pack(const Point &p, double w = 0)
    {
        return {float(p[0]), float(p[1]), float(p[2]), float(w)};
    }

    int materialId(const Material *m)
    {
        if (!m) throw std::runtime_error("Missing material");
        auto [it, added] = materialIds.emplace(m, int(surfaces.size()));
        if (!added) return it->second;
        Surface s = {pack(m->ambient), pack(m->diffuse), pack(m->specular, m->specularFallOff),
                     pack(m->emissive), pack(m->transparent, m->ir)};
        if (m->foo == "wood") s.pattern = 1;
        else if (m->foo == "marble") s.pattern = 2;
        else if (m->tex) {
            const auto &image = m->tex->_image;
            s.width = image.width();
            s.height = image.height();
            s.offset = int(pixels.size());
            if (s.width && s.height) {
                const auto *start = &image(0, 0);
                pixels.insert(pixels.end(), start, start + size_t(s.width) * s.height);
            }
        }
        surfaces.push_back(s);
        return it->second;
    }

    void addPrimitive(const Info &info, const Shape &shape)
    {
        Primitive p = {};
        const auto &m = info.globalToLocal;
        for (int i = 0; i < 3; ++i)
            p.rows[i] = {float(m(i,0)), float(m(i,1)), float(m(i,2)), float(m(i,3))};
        if (auto s = dynamic_cast<const Sphere *>(&shape)) {
            p.centerType = pack(s->center, SphereId);
            p.sizeMaterial = {float(fabs(s->radius)), 0, 0, float(materialId(s->_material))};
        } else if (auto c = dynamic_cast<const Cylinder *>(&shape)) {
            p.centerType = pack(c->center, CylinderId);
            p.sizeMaterial = {float(fabs(c->radius)), float(fabs(c->height)*0.5), 0, float(materialId(c->_material))};
        } else if (auto b = dynamic_cast<const Box *>(&shape)) {
            p.centerType = pack(b->center, BoxId);
            p.sizeMaterial = pack(b->length * 0.5, materialId(b->_material));
        } else if (auto c = dynamic_cast<const Cone *>(&shape)) {
            p.centerType = pack(c->center, ConeId);
            p.sizeMaterial = {float(fabs(c->radius)), float(fabs(c->height)*0.5), 0, float(materialId(c->_material))};
        } else if (auto t = dynamic_cast<const Torus *>(&shape)) {
            p.centerType = pack(t->center, TorusId);
            p.sizeMaterial = {float(fabs(t->iRadius)), float(fabs(t->oRadius)), 0, float(materialId(t->_material))};
        } else if (auto t = dynamic_cast<const Triangle *>(&shape)) {
            p.centerType.w = TriangleId;
            p.sizeMaterial.w = float(materialId(info.material));
            for (int i = 0; i < 3; ++i) {
                const Vertex &v = *t->_v[i];
                p.rows[i] = pack(info.localToGlobal * v.position, v.texCoordinate[0]);
                p.normals[i] = pack(info.normalLocalToGlobal * v.normal, v.texCoordinate[1]);
            }
        } else throw std::runtime_error("Unsupported GPU shape: " + shape.name());
        primitives.push_back(p);
        bounds.push_back(info.localToGlobal * shape.boundingBox());
    }

    static Lamp lamp(const Light *light)
    {
        Lamp l = {};
        l.ambient = pack(light->_ambient);
        l.diffuse = pack(light->_diffuse);
        l.specular = pack(light->_specular);
        if (auto d = dynamic_cast<const DirectionalLight *>(light)) {
            l.direction = pack(d->_direction);
        } else if (auto p = dynamic_cast<const PointLight *>(light)) {
            l.position = pack(p->_location, 1);
            l.attenuation = {float(p->_constAtten), float(p->_linearAtten), float(p->_quadAtten), 0};
            if (auto s = dynamic_cast<const SphereLight *>(p)) l.attenuation.w = float(s->_radius);
        } else if (auto s = dynamic_cast<const SpotLight *>(light)) {
            l.position = pack(s->_location, 2);
            l.direction = pack(s->_direction, cos(s->_cutOffAngle));
            l.attenuation = {float(s->_constAtten), float(s->_linearAtten), float(s->_quadAtten), 0};
            l.specular.w = float(s->_dropOffRate);
        } else throw std::runtime_error("Unsupported GPU light");
        return l;
    }

    void buildTree(int begin, int end)
    {
        int index = int(nodes.size());
        nodes.emplace_back();
        Bounds box = bounds[order[begin]];
        for (int i = begin+1; i < end; ++i) box += bounds[order[i]];
        int leaf = -1;
        if (end == begin+1) leaf = order[begin];
        else {
            Point extent = box[1] - box[0];
            int axis = extent[1] > extent[0] ? 1 : 0;
            if (extent[2] > extent[axis]) axis = 2;
            int mid = begin + (end-begin)/2;
            std::nth_element(order.begin()+begin, order.begin()+mid, order.begin()+end,
                [&](int a, int b) {
                    return bounds[a][0][axis] + bounds[a][1][axis] < bounds[b][0][axis] + bounds[b][1][axis];
                });
            buildTree(begin, mid);
            buildTree(mid, end);
        }
        nodes[index] = {pack(box[0], double(nodes.size())), pack(box[1], leaf)};
    }

    template<class T>
    void upload(int slot, const std::vector<T> &data)
    {
        size_t bytes = data.empty() ? sizeof(T) : data.size()*sizeof(T);
        if (bytes > size_t(maxBufferBytes)) throw std::runtime_error("Scene exceeds GPU storage block size");
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, buffers[slot]);
        glBufferData(GL_SHADER_STORAGE_BUFFER, bytes, data.empty() ? nullptr : data.data(),
                     slot < 2 ? GL_STREAM_DRAW : GL_STATIC_DRAW);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, slot, buffers[slot]);
    }

    void update(const Scene &scene, const GlobalSceneData &global)
    {
        if (ready && !animated) return;
        bounds.clear();
        primitives.clear();
        nodes.clear();
        scene.processOverlapping([&](const Info &, const Shape &s) {
            if (dynamic_cast<const DynamicAffineShape *>(&s)) animated = true;
            return Info::PROPAGATE;
        }, [&](const Info &info, const Shape &s) { addPrimitive(info, s); }, Info());
        order.resize(primitives.size());
        std::iota(order.begin(), order.end(), 0);
        if (!order.empty()) buildTree(0, int(order.size()));
        upload(0, nodes);
        upload(1, primitives);
        if (!ready) {
            std::vector<Lamp> lamps;
            for (const auto *light : global.lights) {
                lamps.push_back(lamp(light));
                if (lamps.back().attenuation.w > 0) areaLights = true;
            }
            upload(2, surfaces);
            upload(3, lamps);
            upload(4, pixels);
            pixels.clear();
            pixels.shrink_to_fit();
            ready = true;
        }
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
        if (glGetError()!=GL_NO_ERROR) throw std::runtime_error("GPU scene upload failed");
    }

    void init()
    {
        if (!GLEW_VERSION_4_3) throw std::runtime_error("OpenGL 4.3 compute shaders unavailable");
        glGetInteger64v(GL_MAX_SHADER_STORAGE_BLOCK_SIZE, &maxBufferBytes);
        const char *source =
#include "gpuTrace.glsl.inl"
        ;
        GLuint shader = glCreateShader(GL_COMPUTE_SHADER);
        glShaderSource(shader, 1, &source, nullptr);
        glCompileShader(shader);
        GLint ok = 0;
        char log[4096] = {};
        glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
            glDeleteShader(shader);
            throw std::runtime_error(std::string("GPU shader compilation: ") + log);
        }
        program = glCreateProgram();
        glAttachShader(program, shader);
        glLinkProgram(program);
        glDeleteShader(shader);
        glGetProgramiv(program, GL_LINK_STATUS, &ok);
        if (!ok) {
            glGetProgramInfoLog(program, sizeof(log), nullptr, log);
            throw std::runtime_error(std::string("GPU shader linking: ") + log);
        }
        glGenBuffers(5, buffers);
        glGenTextures(1, &texture);
        glGenFramebuffers(1, &framebuffer);
    }

    void resize(int w, int h)
    {
        if (width == w && height == h) return;
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glBindTexture(GL_TEXTURE_2D, 0);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
        bool complete = glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        if (!complete) throw std::runtime_error("GPU render target unavailable");
        width = w;
        height = h;
    }

public:
    bool render(const Scene &scene, const GlobalSceneData &global, int w, int h, int depth,
                double cutoff, unsigned lightSamples, Image::Image32 *output)
    {
        if (depth > 8 || depth < 0) {
            std::cerr << "GPU supports depths 0-8; using CPU for this render\n";
            return false;
        }
        if (!program) init();
        bool first = !ready;
        update(scene, global);
        resize(w, h);
        const auto &cam = global.camera;
        Point forward = cam.forward.unit(), right = Point::CrossProduct(forward, cam.up).unit();
        Point up = Point::CrossProduct(right, forward);
        const auto &options = Scene::traceOptions;
        double focus = options.focusDistance;
        if (focus <= 0 && !nodes.empty()) {
            const auto &root = nodes.front();
            Point center(root.low.x + root.high.x, root.low.y + root.high.y, root.low.z + root.high.z);
            focus = (center * 0.5 - cam.position).length();
        }
        glUseProgram(program);
        auto uniform = [&](const char *name) { return glGetUniformLocation(program, name); };
        auto vector = [&](const char *name, const Point &p) {
            glUniform3f(uniform(name), float(p[0]), float(p[1]), float(p[2]));
        };
        vector("eye", cam.position);
        vector("forwardDir", forward);
        vector("rightDir", right);
        vector("upDir", up);
        glUniform1f(uniform("tanHalf"), float(tan(cam.heightAngle * 0.5)));
        glUniform1f(uniform("focus"), focus > 1e-3 ? float(focus) : 1.f);
        glUniform1f(uniform("aperture"), float(options.apertureRadius));
        glUniform1f(uniform("cutoff"), float(cutoff));
        glUniform1i(uniform("maxDepth"), depth);
        glUniform1i(uniform("samples"), options.superSamples);
        glUniform1i(uniform("shadowSamples"), lightSamples);
        glUniform1i(uniform("nodeCount"), int(nodes.size()));
        glUniform1i(uniform("lampCount"), int(global.lights.size()));
        glBindImageTexture(0, texture, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA8);
        int groupsX = (w+7)/8, groupsY = (h+7)/8;
        double cost = double(groupsX)*options.superSamples*(areaLights ? std::max(1u,lightSamples) : 1u);
        int rows = std::max(1, int(131072.0/cost));
        GLint rowOffset = uniform("rowOffset");
        for (int y=0; y<groupsY; y+=rows) {
            glUniform1i(rowOffset, 8*y);
            glDispatchCompute(groupsX, std::min(rows,groupsY-y), 1);
        }
        glMemoryBarrier(GL_FRAMEBUFFER_BARRIER_BIT | GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
        glUseProgram(0);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
        if (output) {
            output->setSize(w, h);
            glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, &(*output)(0,0));
        } else glBlitFramebuffer(0, 0, w, h, 0, h, w, 0, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        GLenum error = glGetError();
        if (error != GL_NO_ERROR) throw std::runtime_error("GPU OpenGL error " + std::to_string(error));
        if (first) std::cout << "GPU ray tracing: " << glGetString(GL_RENDERER) << ", "
                             << primitives.size() << " primitives, " << nodes.size() << " BVH nodes" << std::endl;
        return true;
    }
};
}
