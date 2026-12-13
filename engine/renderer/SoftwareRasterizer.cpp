#include "renderer/SoftwareRasterizer.h"
#include "core/Logger.h"
#include <cstdlib>
#include <cstdio>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <algorithm>

namespace zenigh {

namespace {

// Conversion linéaire -> sRGB via la table du Target (indexée sur [0,1]).
inline std::uint8_t GammaToSRGB(float c, const SoftwareRasterizer::GammaTable& table) {
    const float clamped = c < 0.0f ? 0.0f : (c > 1.0f ? 1.0f : c);
    return table.v[static_cast<int>(clamped * 4096.0f)];
}

} // namespace

void SoftwareRasterizer::GammaTable::Build(float g) {
    gamma = g;
    for (int i = 0; i <= 4096; ++i)
        v[i] = static_cast<std::uint8_t>(
            Clampf(std::pow(static_cast<float>(i) / 4096.0f, 1.0f / g), 0.0f, 1.0f) * 255.0f + 0.5f);
}

// ---------------------------------------------------------------------------
// Framebuffer
// ---------------------------------------------------------------------------
void Framebuffer::Resize(int w, int h) {
    width = std::max(0, w);
    height = std::max(0, h);
    pixels.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4, 0);
}

void Framebuffer::Clear(const Vec4& color) {
    auto toByte = [](float v) { return static_cast<std::uint8_t>(Clampf(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
    const std::uint8_t r = toByte(color.x), g = toByte(color.y), b = toByte(color.z),
                      a = toByte(color.w);
    for (std::size_t i = 0; i < pixels.size(); i += 4) {
        pixels[i] = r;
        pixels[i + 1] = g;
        pixels[i + 2] = b;
        pixels[i + 3] = a;
    }
}

bool Framebuffer::SavePpm(const char* path) const {
    if (!IsValid()) return false;
    std::FILE* f = std::fopen(path, "wb");
    if (!f) return false;
    std::fprintf(f, "P6\n%d %d\n255\n", width, height);
    std::vector<std::uint8_t> rgb(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3);
    for (std::size_t i = 0, j = 0; i < pixels.size(); i += 4, j += 3) {
        rgb[j] = pixels[i];
        rgb[j + 1] = pixels[i + 1];
        rgb[j + 2] = pixels[i + 2];
    }
    const std::size_t written = std::fwrite(rgb.data(), 1, rgb.size(), f);
    std::fclose(f);
    return written == rgb.size();
}

float Framebuffer::Coverage() const {
    if (pixels.empty()) return 0.0f;
    std::size_t lit = 0;
    for (std::size_t i = 0; i < pixels.size(); i += 4)
        if (pixels[i] > 2 || pixels[i + 1] > 2 || pixels[i + 2] > 2) ++lit;
    return static_cast<float>(lit) / static_cast<float>(pixels.size() / 4);
}

// ---------------------------------------------------------------------------
// Rendu
// ---------------------------------------------------------------------------
void SoftwareRasterizer::Render(Framebuffer& target, const Camera& camera,
                                const std::vector<RasterItem>& items,
                                const std::vector<DirectionalLight>& dirLights,
                                const std::vector<PointLight>& pointLights, const RenderSettings& settings,
                                RenderStats* stats) {
    RenderStats local{};
    RenderStats& st = stats ? *stats : local;
    st = RenderStats{};

    const int ss = std::max(1, std::min(settings.supersampling, 3));
    // Si la cible n'a pas de pixels (Resize oublié par l'appelant), le rendu
    // serait silencieusement vide : on lui donne une taille par défaut explicite.
    if (!target.IsValid()) {
        Logger::Warn("SoftwareRasterizer::Render : framebuffer vide, redimensionné en 640x400");
        target.Resize(640, 400);
    }
    const int w = target.width;
    const int h = target.height;
    if (w <= 0 || h <= 0) return;

    Framebuffer hi;
    Framebuffer* fb = &target;
    if (ss > 1) {
        hi.Resize(w * ss, h * ss);
        fb = &hi;
    }

    // Profondeur + ciel en dégradé.
    std::vector<float> depth(static_cast<std::size_t>(fb->width) * static_cast<std::size_t>(fb->height),
                             std::numeric_limits<float>::max());
    for (int y = 0; y < fb->height; ++y) {
        const float t = fb->height > 1 ? static_cast<float>(y) / static_cast<float>(fb->height - 1) : 0.0f;
        const Vec3 sky = Lerp(settings.skyTop, settings.skyBottom, t);
        for (int x = 0; x < fb->width; ++x) {
            std::uint8_t* p = fb->PixelAt(x, y);
            p[0] = static_cast<std::uint8_t>(Clampf(sky.x, 0.0f, 1.0f) * 255.0f + 0.5f);
            p[1] = static_cast<std::uint8_t>(Clampf(sky.y, 0.0f, 1.0f) * 255.0f + 0.5f);
            p[2] = static_cast<std::uint8_t>(Clampf(sky.z, 0.0f, 1.0f) * 255.0f + 0.5f);
            p[3] = 255;
        }
    }

    const float aspect = static_cast<float>(w) / static_cast<float>(h);
    const Mat4 view = camera.View();
    const Mat4 proj = camera.Projection(aspect);
    const Mat4 mvpCam = proj * view;
    const Vec3 forward = Normalized(camera.target - camera.position);
    const float tanHalf = std::tan(camera.fovYDegrees * 0.5f * kDegToRad);

    // Culling frustum grossier par sphère englobante.
    auto sphereVisible = [&](const Vec3& center, float radius) {
        const Vec3 rel = center - camera.position;
        const float along = Dot(rel, forward);
        if (along + radius < camera.nearZ) return false;
        if (along - radius > camera.farZ) return false;
        const float vSize = std::max(along, 0.0f) * tanHalf;
        const float hSize = vSize * aspect;
        const Vec3 toCenter = rel - forward * along;
        const float offset = Length(toCenter);
        const float maxOffset = std::sqrt(vSize * vSize + hSize * hSize);
        return offset - radius < maxOffset * 1.45f;
    };

    // Directions « vers la lumière » calculées une seule fois par image.
    std::vector<Vec3> lightDirs;
    lightDirs.reserve(dirLights.size());
    for (const DirectionalLight& l : dirLights) lightDirs.push_back(Normalized(-l.direction));

    GammaTable gammaTable;
    gammaTable.Build(settings.gamma > 0.1f ? settings.gamma : 2.2f);

    Target tg;
    tg.gammaTable = &gammaTable;
    tg.fb = fb;
    tg.depth = depth.data();
    tg.camera = &camera;
    tg.dirs = &dirLights;
    tg.dirNormals = &lightDirs;
    tg.points = &pointLights;
    tg.settings = &settings;
    tg.stats = &st;

    for (const RasterItem& item : items) {
        if (!item.mesh || !item.mesh->IsValid()) continue;
        const Mat4 mvp = mvpCam * item.model;
        const Mat3 itemNormals = Mat3::NormalMatrixFromMat4(item.model);

        const Vec3 localCenter = item.mesh->bounds.Center();
        const float localRadius = item.mesh->bounds.Radius();
        const float maxScale = std::max({Length(item.model.TransformDirection(Vec3{1, 0, 0})),
                                         Length(item.model.TransformDirection(Vec3{0, 1, 0})),
                                         Length(item.model.TransformDirection(Vec3{0, 0, 1}))});
        const Vec3 worldCenter = item.model.TransformPoint(localCenter);
        if (!sphereVisible(worldCenter, localRadius * maxScale)) {
            st.trianglesCulled += item.mesh->TriangleCount();
            continue;
        }

        const auto& verts = item.mesh->vertices;
        const auto& idx = item.mesh->indices;
        for (std::size_t t = 0; t + 2 < idx.size(); t += 3) {
            ++st.trianglesSubmitted;
            ClipVertex cv[3];
            for (int k = 0; k < 3; ++k) {
                const Vertex& v = verts[idx[t + static_cast<std::size_t>(k)]];
                const Vec3 world = item.model.TransformPoint(v.position);
                cv[k].clip = mvp * Vec4{world.x, world.y, world.z, 1.0f};
                cv[k].worldPos = world;
                cv[k].normal = Normalized(itemNormals * v.normal);
                cv[k].color = item.baseColor;
                cv[k].emission = item.emission;
                cv[k].roughness = item.roughness;
                cv[k].metallic = item.metallic;
            }
            DrawClipped(cv[0], cv[1], cv[2], tg, item.doubleSided, fb->width, fb->height);
        }
    }

    // Résolution SSAA vers la cible.
    if (ss > 1) {
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                std::uint32_t r = 0, g = 0, b = 0;
                for (int sy = 0; sy < ss; ++sy)
                    for (int sx = 0; sx < ss; ++sx) {
                        const std::uint8_t* p = hi.PixelAt(x * ss + sx, y * ss + sy);
                        r += p[0];
                        g += p[1];
                        b += p[2];
                    }
                const std::uint32_t n = static_cast<std::uint32_t>(ss * ss);
                std::uint8_t* dst = target.PixelAt(x, y);
                dst[0] = static_cast<std::uint8_t>(r / n);
                dst[1] = static_cast<std::uint8_t>(g / n);
                dst[2] = static_cast<std::uint8_t>(b / n);
                dst[3] = 255;
            }
        }
    }
}

void SoftwareRasterizer::DrawClipped(ClipVertex a, ClipVertex b, ClipVertex c, const Target& target,
                                     bool doubleSided, int width, int height) {
    // Découpe du triangle contre le plan proche (w > 0) EN ESPACE HOMOGÈNE, puis
    // projection. On n'interpole jamais 1/w entre un sommet clippé et un sommet
    // lointain : l'intersection est calculée sur les coordonnées (x,y,z,w), ce
    // qui donne un point physiquement correct sur le plan proche.
    // Test du plan proche en espace homogène : un point est devant si z + w > 0
    // (Vulkan, z_ndc dans [0,1]) ce qui équivaut à w > nearZ pour un point sur
    // l'axe. On utilise le near de la caméra, jamais une valeur arbitraire.
    const float kNearW = target.camera ? std::max(target.camera->nearZ, 1e-3f) : 1e-3f;
    const ClipVertex input[3] = {a, b, c};

    auto project = [width, height](const ClipVertex& v, ShadedVertex& out) {
        const float w = v.clip.w > 1e-9f ? v.clip.w : 1e-9f;
        out.sx = (v.clip.x / w * 0.5f + 0.5f) * static_cast<float>(width);
        out.sy = (0.5f - v.clip.y / w * 0.5f) * static_cast<float>(height);
        out.zClip = v.clip.z;          // profondeur homogène : z_ndc = zClip / w
        out.w = w;
        out.worldPos = v.worldPos;
        out.normal = v.normal;
        out.color = v.color;
        out.emission = v.emission;
        out.roughness = v.roughness;
        out.metallic = v.metallic;
    };

    int insideCount = 0;
    for (const ClipVertex& v : input)
        if (v.clip.w > kNearW) ++insideCount;
    if (insideCount == 0) return;

    if (insideCount == 3) {
        ShadedVertex s[3];
        for (int i = 0; i < 3; ++i) project(input[i], s[i]);
        Rasterize(s[0], s[1], s[2], target, doubleSided);
        return;
    }

    // Intersection du segment (cur -> next) avec le plan w = kNearW, en
    // interpolant TOUTES les composantes homogènes (dont w) par le même t.
    auto cut = [kNearW](const ClipVertex& cur, const ClipVertex& next) {
        // t tel que w(t) = kNearW.  denom ne peut pas être nul quand les deux
        // sommets sont de part et d'autre du plan.
        const float denom = next.clip.w - cur.clip.w;
        const float t = std::fabs(denom) > 1e-12f ? (kNearW - cur.clip.w) / denom : 0.0f;
        ClipVertex r;
        r.clip = cur.clip + (next.clip - cur.clip) * t;
        r.worldPos = Lerp(cur.worldPos, next.worldPos, t);
        r.normal = Normalized(Lerp(cur.normal, next.normal, t));
        r.color = cur.color;
        r.emission = cur.emission;
        r.roughness = cur.roughness;
        r.metallic = cur.metallic;
        return r;
    };

    ClipVertex poly[4];
    int count = 0;
    for (int i = 0; i < 3; ++i) {
        const ClipVertex& cur = input[i];
        const ClipVertex& next = input[(i + 1) % 3];
        const bool curIn = cur.clip.w > kNearW;
        const bool nextIn = next.clip.w > kNearW;
        if (curIn) poly[count++] = cur;
        if (curIn != nextIn) poly[count++] = cut(cur, next);
    }
    if (count < 3) return;

    ShadedVertex s[4];
    for (int i = 0; i < count; ++i) project(poly[i], s[i]);
    Rasterize(s[0], s[1], s[2], target, doubleSided);
    if (count == 4) Rasterize(s[0], s[2], s[3], target, doubleSided);
}

void SoftwareRasterizer::Rasterize(const ShadedVertex& v0, const ShadedVertex& v1, const ShadedVertex& v2,
                                   const Target& target, bool doubleSided) {
    Framebuffer& fb = *target.fb;
    const RenderSettings& settings = *target.settings;
    const Camera& camera = *target.camera;
    RenderStats& st = *target.stats;

    // Back-face culling en espace monde : la normale doit pointer vers la caméra.
    const Vec3 centroid = (v0.worldPos + v1.worldPos + v2.worldPos) * (1.0f / 3.0f);
    const Vec3 avgNormal = v0.normal + v1.normal + v2.normal;
    if (!doubleSided && Dot(avgNormal, camera.position - centroid) <= 0.0f) {
        ++st.trianglesCulled;
        return;
    }

    // Aire orientée en espace écran. On NE réordonne PAS les sommets : les
    // barycentriques doivent rester attachés aux arêtes d'origine, sinon toutes
    // les valeurs deviennent négatives. Le signe est absorbé par invArea.
    const ShadedVertex* a = &v0;
    const ShadedVertex* b = &v1;
    const ShadedVertex* c = &v2;
    const float area = (b->sx - a->sx) * (c->sy - a->sy) - (b->sy - a->sy) * (c->sx - a->sx);
    if (std::fabs(area) < 1e-9f) return;               // triangle dégénéré
    const float invArea = 1.0f / area;

    // Bornes écran du triangle, explicitement bornées à l'image. Les valeurs
    // démesurées (triangles traversant le plan proche) sont tronquées AVANT la
    // conversion en entier, pour éviter tout débordement indéfini.
    const float fx0 = std::min({a->sx, b->sx, c->sx});
    const float fx1 = std::max({a->sx, b->sx, c->sx});
    const float fy0 = std::min({a->sy, b->sy, c->sy});
    const float fy1 = std::max({a->sy, b->sy, c->sy});
    if (fx1 < 0.0f || fy1 < 0.0f || fx0 > static_cast<float>(fb.width) ||
        fy0 > static_cast<float>(fb.height))
        return;                                        // entièrement hors écran
    const int minX = static_cast<int>(std::max(0.0f, std::floor(fx0)));
    const int maxX = static_cast<int>(std::min(static_cast<float>(fb.width - 1), std::ceil(fx1)));
    const int minY = static_cast<int>(std::max(0.0f, std::floor(fy0)));
    const int maxY = static_cast<int>(std::min(static_cast<float>(fb.height - 1), std::ceil(fy1)));
    if (minX > maxX || minY > maxY) return;

    const Vec2 e0{c->sx - b->sx, c->sy - b->sy};
    const Vec2 e1{a->sx - c->sx, a->sy - c->sy};

    // 1/w par sommet : une seule fois par triangle.
    const float iwa = 1.0f / a->w, iwb = 1.0f / b->w, iwc = 1.0f / c->w;
    const float zA = a->zClip * iwa, zB = b->zClip * iwb, zC = b->zClip * iwc;

    // Variables de rendu constantes pour tout le triangle.
    const Vec3 eye = camera.position;
    const float fogD2 = settings.fogDensity * settings.fogDensity;
    const std::size_t stride = static_cast<std::size_t>(fb.width);

    for (int y = minY; y <= maxY; ++y) {
        const float py = static_cast<float>(y) + 0.5f;
        const std::size_t rowBase = static_cast<std::size_t>(y) * stride;
        for (int x = minX; x <= maxX; ++x) {
            const float px = static_cast<float>(x) + 0.5f;
            // Forme exacte (équivalents aux équations d'arête, sans dérive
            // d'accumulation) : c'est la version vérifiée par les tests.
            const float w0 = (e0.x * (py - b->sy) - e0.y * (px - b->sx)) * invArea;
            const float w1 = (e1.x * (py - c->sy) - e1.y * (px - c->sx)) * invArea;
            const float w2 = 1.0f - w0 - w1;
            if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;

            // Perspective correcte : on interpole attributs/w puis on divise.
            const float iw = w0 * iwa + w1 * iwb + w2 * iwc;
            if (iw <= 1e-12f) continue;
            float* d = &target.depth[rowBase + static_cast<std::size_t>(x)];
            // zA/zB/zC valent déjà z_ndc (zClip/w) : la profondeur interpolée est
            // directement la moyenne pondérée par les k_i, SANS redivision.
            const float z = w0 * zA + w1 * zB + w2 * zC;
            if (z < 0.0f || z > 1.0f) continue;
            if (settings.depthTest && z >= *d) continue;
            *d = z;

            const float k0 = w0 * iwa / iw, k1 = w1 * iwb / iw, k2 = w2 * iwc / iw;
            const Vec3 nRaw = a->normal * k0 + b->normal * k1 + c->normal * k2;
            const float nLen2 = Dot(nRaw, nRaw);
            // Renormalisation conditionnelle : évite un sqrt par fragment dans
            // le cas courant (normale déjà quasi unitaire).
            const Vec3 n = (nLen2 > 0.81f && nLen2 < 1.21f)
                               ? nRaw
                               : (nLen2 > 1e-12f ? nRaw * (1.0f / std::sqrt(nLen2)) : Vec3{0, 1, 0});
            const Vec3 pos = a->worldPos * k0 + b->worldPos * k1 + c->worldPos * k2;
            const Vec3 albedo = a->color * k0 + b->color * k1 + c->color * k2;

            const float roughness = Clampf(a->roughness, 0.04f, 1.0f);
            const float metallic = Clampf(a->metallic, 0.0f, 1.0f);
            const Vec3 toEye = eye - pos;
            const float eyeDist2 = Dot(toEye, toEye);
            const bool needView = settings.specularStrength > 0.0f || fogD2 > 0.0f;
            float invEyeDist = 0.0f;
            Vec3 viewDir{0, 0, 1};
            if (needView) {
                invEyeDist = eyeDist2 > 1e-12f ? 1.0f / std::sqrt(eyeDist2) : 0.0f;
                viewDir = toEye * invEyeDist;
            }
            Vec3 color = Mul(settings.ambient, albedo);
            const float emissionScale = 1.0f;

            const std::vector<Vec3>& lnorm = *target.dirNormals;
            for (std::size_t li = 0; li < target.dirs->size(); ++li) {
                const DirectionalLight& l = (*target.dirs)[li];
                const Vec3& ldir = lnorm[li];
                const float ndl = Dot(n, ldir);
                if (ndl <= 0.0f) continue;
                const float intensity = l.intensity * ndl;
                color += Mul(albedo, l.color) * intensity;
                if (settings.specularStrength > 0.0f) {
                    // h non normalisé ; ndh normalisé via 1/sqrt(|h|²).
                    const Vec3 h = ldir + viewDir;
                    const float hLen2 = Dot(h, h);
                    const float ndhRaw = Dot(n, h);
                    if (ndhRaw > 0.0f && hLen2 > 1e-9f) {
                        const float ndh = ndhRaw * (1.0f / std::sqrt(hLen2));
                        const float sharpness = 2.0f / (roughness * roughness + 1e-3f) - 2.0f;
                        const float spec = sharpness > 64.0f
                            ? std::pow(ndh, std::min(sharpness, 200.0f))
                            : ndh * ndh * ndh * ndh * ndh * ndh * ndh * ndh;
                        color += l.color * (spec * settings.specularStrength * l.intensity * (1.0f - roughness));
                    }
                }
            }
            for (const PointLight& pl : *target.points) {
                const Vec3 toLight = pl.position - pos;
                const float dist2 = Dot(toLight, toLight);
                if (dist2 > pl.range * pl.range || dist2 < 1e-12f) continue;
                const float dist = std::sqrt(dist2);
                const Vec3 ldir = toLight * (1.0f / dist);
                const float ndl = Dot(n, ldir);
                if (ndl <= 0.0f) continue;
                const float falloff = 1.0f - dist / pl.range;
                const float atten = falloff * falloff * pl.intensity * ndl;
                color += Mul(albedo, pl.color) * atten;
                if (settings.specularStrength > 0.0f) {
                    const Vec3 h = ldir + viewDir;
                    const float hLen2 = Dot(h, h);
                    const float ndhRaw = Dot(n, h);
                    if (ndhRaw > 0.0f && hLen2 > 1e-9f) {
                        // ndh^32 = (ndhRaw²/hLen²)^16 : pas de sqrt nécessaire.
                        const float ndh2 = ndhRaw * ndhRaw / hLen2;
                        const float spec = ndh2 * ndh2 * ndh2 * ndh2 * ndh2 * ndh2 * ndh2 * ndh2;
                        color += pl.color * (spec * settings.specularStrength * atten);
                    }
                }
            }
            color += a->emission * emissionScale;
            if (metallic > 0.0f) color = color * (1.0f - 0.3f * metallic) + albedo * (0.3f * metallic);

            if (fogD2 > 0.0f) {
                const float fog = 1.0f - std::exp(-fogD2 * eyeDist2);
                color = Lerp(color, settings.fogColor, Clampf(fog, 0.0f, 1.0f));
            }

            std::uint8_t* p = &fb.pixels[(rowBase + static_cast<std::size_t>(x)) * 4];
            // Gamma rapide : approximation en racine carrée double (gamma 2.2 ~ x^(1/2.2)).
            // pow() était appelé 3 fois par fragment ; c'était le poste de coût principal.
            // Gamma : pow reste le seul calcul exact acceptable. Pour amortir son
            // coût dans les zones sombres (la majorité), on utilise une table
            // précalculée de 4096 entrées sur [0,1].
            const GammaTable& gammaTable = *target.gammaTable;
            p[0] = GammaToSRGB(color.x, gammaTable);
            p[1] = GammaToSRGB(color.y, gammaTable);
            p[2] = GammaToSRGB(color.z, gammaTable);
            p[3] = 255;
            ++st.fragments;
        }
    }
    ++st.trianglesDrawn;
}

} // namespace zenigh
