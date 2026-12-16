R"GLSL(#version 430
layout(local_size_x=8, local_size_y=8) in;
layout(rgba8, binding=0) uniform writeonly image2D targetImage;

struct Node { vec4 low, high; };
struct Primitive { vec4 centerType, sizeMaterial, rows[3], normals[3]; };
struct Surface {
    vec4 ambient, diffuse, specular, emission, transmission;
    int offset, width, height, pattern;
};
struct Lamp { vec4 ambient, diffuse, specular, position, direction, attenuation; };
layout(std430, binding=0) readonly buffer Tree { Node nodes[]; };
layout(std430, binding=1) readonly buffer Geometry { Primitive objects[]; };
layout(std430, binding=2) readonly buffer Materials { Surface surfaces[]; };
layout(std430, binding=3) readonly buffer Lights { Lamp lamps[]; };
layout(std430, binding=4) readonly buffer Textures { uint pixels[]; };
uniform vec3 eye, forwardDir, rightDir, upDir;
uniform float tanHalf, focus, aperture, cutoff;
uniform int maxDepth, samples, shadowSamples, nodeCount, lampCount, rowOffset;
const float bias = 0.0001, farLimit = 1e30, tau = 6.28318530718;
const int sphereId=0, cylinderId=1, boxId=2, coneId=3, torusId=4, triangleId=5;
struct Hit { float t; int material; vec3 normal; vec2 uv; };
uint seed;

float random01()
{
    seed = 1664525u * seed + 1013904223u;
    uint x = (seed ^ (seed >> 16)) * 2246822519u;
    return float(x ^ (x >> 13)) * (1.0 / 4294967296.0);
}

vec3 reciprocal(vec3 d)
{
    return 1.0 / mix(d, vec3(1e-30), lessThan(abs(d), vec3(1e-30)));
}

float largest(vec3 v) { return max(v.x, max(v.y, v.z)); }
float smallest(vec3 v) { return min(v.x, min(v.y, v.z)); }

void triangleHit(Primitive p, vec3 origin, vec3 dir, inout Hit hit)
{
    vec3 a = p.rows[0].xyz, e1 = p.rows[1].xyz - a, e2 = p.rows[2].xyz - a;
    vec3 h = cross(dir, e2);
    float det = dot(e1, h);
    if (abs(det) < 1e-12) return;
    vec3 s = origin - a, q = cross(s, e1);
    float u = dot(s, h) / det, v = dot(dir, q) / det, t = dot(e2, q) / det;
    if (u < 0 || v < 0 || u+v > 1 || t <= bias || t >= hit.t) return;
    vec3 bary = vec3(1.0-u-v, u, v);
    vec3 n = mat3(p.normals[0].xyz, p.normals[1].xyz, p.normals[2].xyz) * bary;
    if (dot(n,n) < 1e-16) n = cross(e1, e2);
    vec2 uv = vec2(dot(bary, vec3(p.rows[0].w, p.rows[1].w, p.rows[2].w)),
                   dot(bary, vec3(p.normals[0].w, p.normals[1].w, p.normals[2].w)));
    hit = Hit(t, int(p.sizeMaterial.w), normalize(n), uv);
}

void intersectObject(int id, vec3 origin, vec3 dir, float entry, float exitT, inout Hit hit)
{
    Primitive p = objects[id];
    int kind = int(p.centerType.w);
    if (kind == triangleId) {
        triangleHit(p, origin, dir, hit);
        return;
    }
    mat3 normalMatrix = mat3(p.rows[0].xyz, p.rows[1].xyz, p.rows[2].xyz);
    vec3 o = origin * normalMatrix + vec3(p.rows[0].w, p.rows[1].w, p.rows[2].w) - p.centerType.xyz;
    vec3 d = dir * normalMatrix;
    float r = p.sizeMaterial.x, halfH = p.sizeMaterial.y;
    float t = hit.t;
    vec3 n = vec3(0);
    vec2 uv = vec2(0);
    if (kind == sphereId) {
        float a = dot(d, d);
        float middle = -dot(o,d) / a;
        vec3 closest = o + middle*d;
        float disc = (r*r - dot(closest,closest)) / a;
        if (disc < 0) return;
        float s = sqrt(disc);
        t = middle-s > bias ? middle-s : middle+s;
        if (t <= bias || t >= hit.t) return;
        n = normalize(o + d*t);
        uv = vec2(0.5 + atan(n.x, n.z)/tau, acos(clamp(n.y,-1.0,1.0))*2.0/tau);
    } else if (kind == boxId) {
        vec3 h = abs(p.sizeMaterial.xyz), invD = reciprocal(d);
        vec3 a = (-h-o)*invD, b = (h-o)*invD;
        float nearT = largest(min(a,b)), farT = smallest(max(a,b));
        if (nearT > farT) return;
        t = nearT > bias ? nearT : farT;
        if (t <= bias || t >= hit.t) return;
        vec3 pt = o + d*t, dist = abs(abs(pt)-h);
        int axis = dist.x <= dist.y ? 0 : 1;
        if (dist.z < dist[axis]) axis = 2;
        n[axis] = sign(pt[axis]);
    } else if (kind == cylinderId || kind == coneId) {
        if (halfH <= 0) return;
        bool cone = kind == coneId;
        float slope = cone ? r/(2.0*halfH) : 0;
        float radius = cone ? slope*(halfH-o.y) : r;
        float a = dot(d.xz,d.xz) - slope*slope*d.y*d.y;
        float b = dot(o.xz,d.xz) + slope*radius*d.y;
        float c = dot(o.xz,o.xz) - radius*radius;
        float disc = b*b - a*c;
        if (disc >= 0) {
            float q = -b - (b < 0 ? -sqrt(disc) : sqrt(disc));
            vec2 roots = vec2(abs(a)>1e-15 ? q/a : farLimit, q!=0 ? c/q : farLimit);
            for (int i=0; i<2; ++i) {
                float x = roots[i];
                if (x <= bias || x >= t) continue;
                vec3 pt = o + d*x;
                if (abs(pt.y) > halfH) continue;
                t = x;
                n = vec3(pt.x, slope*slope*(halfH-pt.y), pt.z);
            }
        }
        if (abs(d.y)>1e-15) {
            for (int side=-1; side<=1; side+=2) {
                if (cone && side == 1) break;
                float x = (float(side)*halfH-o.y)/d.y;
                vec2 pt = o.xz + d.xz*x;
                if (x > bias && x < t && dot(pt,pt) <= r*r) {
                    t = x;
                    n = vec3(0, side, 0);
                }
            }
        }
    } else if (kind == torusId) {
        float x = max(entry, bias*1.1);
        float speed = length(d);
        for (int i=0; i<96 && x<=exitT && x<t; ++i) {
            vec3 pt = o + d*x;
            float radial = length(pt.xz);
            float distanceToSurface = abs(length(vec2(radial-r, pt.y))-halfH);
            if (distanceToSurface < 1e-6) {
                n = pt - vec3(pt.x,0,pt.z)*(r/max(radial,1e-10));
                t = x;
                break;
            }
            x += distanceToSurface/speed;
        }
    }
    if (t < hit.t && dot(n,n)>0)
        hit = Hit(t, int(p.sizeMaterial.w), normalize(normalMatrix*n), uv);
}

Hit nearest(vec3 origin, vec3 dir, float limit)
{
    Hit hit = Hit(limit, -1, vec3(0), vec2(0));
    vec3 invD = reciprocal(dir);
    int index = 0;
    while (index < nodeCount) {
        Node node = nodes[index];
        vec3 a = (node.low.xyz-origin-1e-5)*invD, b = (node.high.xyz-origin+1e-5)*invD;
        float entry = largest(min(a,b)), exitT = smallest(max(a,b));
        if (max(entry,bias) > min(exitT,hit.t)) {
            index = int(node.low.w);
            continue;
        }
        if (node.high.w >= 0) intersectObject(int(node.high.w), origin, dir, entry, exitT, hit);
        ++index;
    }
    return hit;
}
)GLSL"
R"GLSL(
vec3 visibility(vec3 origin, vec3 dir, float limit)
{
    vec3 transmission = vec3(1);
    for (int i=0; i<32; ++i) {
        Hit h = nearest(origin, dir, limit);
        if (h.material < 0) break;
        transmission *= surfaces[h.material].transmission.rgb;
        if (largest(transmission) <= cutoff) break;
        origin += dir*h.t;
        limit -= h.t;
    }
    return transmission;
}

vec3 lighting(vec3 pos, vec3 dir, vec3 normal, Surface m)
{
    vec3 color = m.emission.rgb;
    for (int i=0; i<lampCount; ++i) {
        Lamp l = lamps[i];
        color += l.ambient.rgb*m.ambient.rgb;
        vec3 delta = l.position.xyz-pos;
        float dist = length(delta), strength = 1;
        vec3 toLight = -l.direction.xyz;
        if (l.position.w > 0) {
            if (dist <= bias) continue;
            toLight = delta/dist;
            float falloff = dot(l.attenuation.xyz, vec3(1, dist, dist*dist));
            if (falloff > 1e-10) strength /= falloff;
            if (l.position.w == 2) {
                float cosine = dot(-toLight, l.direction.xyz);
                if (cosine < l.direction.w) continue;
                strength *= pow(max(0.0,cosine), l.specular.w);
            }
        }
        float diffuse = dot(normal, toLight);
        if (diffuse <= 0) continue;
        float rv = dot(reflect(-toLight,normal), -dir);
        float spec = rv > 0 ? pow(rv,m.specular.w) : 0;
        vec3 direct = l.diffuse.rgb*m.diffuse.rgb*diffuse + l.specular.rgb*m.specular.rgb*spec;
        vec3 visible;
        if (l.attenuation.w > 0 && shadowSamples > 0) {
            visible = vec3(0);
            for (int j=0; j<shadowSamples; ++j) {
                float z = random01()*2-1, a = random01()*tau, r = sqrt(max(0.0,1-z*z));
                vec3 d = delta + l.attenuation.w*vec3(r*cos(a), r*sin(a), z);
                visible += visibility(pos, normalize(d), length(d)-bias);
            }
            visible /= float(shadowSamples);
        } else if (l.attenuation.w > 0) visible = vec3(1);
        else visible = visibility(pos, toLight, l.position.w > 0 ? dist-bias : farLimit);
        color += strength*direct*visible;
    }
    return color;
}

float noise3(vec3 p)
{
    vec3 f = fract(p), w = f*f*f*(f*(f*6.0-15.0)+10.0);
    float sum = 0;
    for (int i=0; i<8; ++i) {
        ivec3 corner = ivec3(i&1, (i>>1)&1, (i>>2)&1);
        uvec3 cell = uvec3(ivec3(floor(p))+corner);
        uint h = cell.x*374761393u + cell.y*668265263u + cell.z*2147483647u;
        h = (h^(h>>13))*1274126177u;
        h = (h^(h>>16))&15u;
        vec3 d = f-vec3(corner);
        float u = h<8u ? d.x : d.y;
        float v = h<4u ? d.y : (h==12u || h==14u ? d.x : d.z);
        vec3 weight = mix(1.0-w,w,vec3(corner));
        sum += weight.x*weight.y*weight.z*(((h&1u)!=0u ? -u : u)+((h&2u)!=0u ? -v : v));
    }
    return sum;
}

vec3 texel(Surface m, int x, int y)
{
    return unpackUnorm4x8(pixels[m.offset + x + y*m.width]).rgb;
}

vec3 tint(Surface m, vec2 uv, vec3 pos)
{
    if (m.pattern != 0) {
        vec3 p = pos*(m.pattern == 1 ? 4.0 : 3.0);
        float sum = 0, amplitude = 0.5;
        for (int i=0; i<5; ++i) {
            sum += amplitude*noise3(p);
            p *= 2;
            amplitude *= 0.5;
        }
        if (m.pattern == 1)
            return mix(vec3(.35,.18,.07), vec3(.72,.53,.30), abs(sin(length(pos.xz)*16+6*sum)));
        return mix(vec3(.25,.28,.35), vec3(.9,.9,.92), .5+.5*sin(pos.x*8+8*sum));
    }
    if (m.width <= 0 || m.height <= 0) return vec3(1);
    ivec2 last = ivec2(m.width-1,m.height-1);
    vec2 coord = clamp(uv,0,1)*vec2(last), f = fract(coord);
    ivec2 a = ivec2(coord), b = min(a+1,last);
    return mix(mix(texel(m,a.x,a.y), texel(m,b.x,a.y), f.x),
               mix(texel(m,a.x,b.y), texel(m,b.x,b.y), f.x), f.y);
}

struct Beam { vec3 origin, dir, weight; int depth; };
vec3 trace(vec3 origin, vec3 dir)
{
    Beam stack[9];
    stack[0] = Beam(origin, dir, vec3(1), 0);
    int count = 1;
    vec3 result = vec3(0);
    while (count > 0) {
        Beam ray = stack[--count];
        Hit hit = nearest(ray.origin, ray.dir, farLimit);
        if (hit.material < 0) continue;
        Surface m = surfaces[hit.material];
        vec3 pos = ray.origin + hit.t*ray.dir;
        result += ray.weight*tint(m,hit.uv,pos)*lighting(pos,ray.dir,hit.normal,m);
        if (ray.depth >= maxDepth) continue;
        bool outside = dot(ray.dir,hit.normal)<0;
        vec3 reflection = ray.weight*m.specular.rgb;
        if (outside && largest(reflection)>cutoff)
            stack[count++] = Beam(pos, reflect(ray.dir,hit.normal), reflection, ray.depth+1);
        vec3 transmission = ray.weight*m.transmission.rgb;
        if (largest(transmission)>cutoff && m.transmission.w>0) {
            float eta = outside ? 1.0/m.transmission.w : m.transmission.w;
            vec3 d = refract(ray.dir, outside ? hit.normal : -hit.normal, eta);
            if (dot(d,d)>0) stack[count++] = Beam(pos, normalize(d), transmission, ray.depth+1);
        }
    }
    return result;
}

void main()
{
    ivec2 pixel = ivec2(gl_GlobalInvocationID.xy), size = imageSize(targetImage);
    pixel.y += rowOffset;
    if (any(greaterThanEqual(pixel,size))) return;
    seed = uint(pixel.x + size.x*pixel.y) ^ 0x9e3779b9u;
    vec3 color = vec3(0);
    for (int i=0; i<samples; ++i) {
        vec2 subpixel = vec2(0.5);
        if (samples > 1) {
            subpixel.x = (float(i)+random01())/float(samples);
            subpixel.y = random01();
        }
        vec2 coord = (2.0*(vec2(pixel)+subpixel)-vec2(size))*tanHalf/float(size.y);
        vec3 dir = normalize(forwardDir + coord.x*rightDir - coord.y*upDir);
        vec3 lens = vec3(0);
        if (aperture > 0) {
            float angle = tau*random01(), r = aperture*sqrt(random01());
            lens = r*(rightDir*cos(angle)+upDir*sin(angle));
        }
        color += trace(eye+lens, normalize(dir*focus-lens));
    }
    imageStore(targetImage, pixel, vec4(color/float(samples),1));
}
)GLSL"
