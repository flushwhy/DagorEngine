#include "editor_app.h"
#include "city_walk_test.h"
#include "gltf_loader.h"
#include <filesystem>
#include "material_palette.h"
#include "ui_theme.h"
#include "viewport_helpers.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>
#include <raylib.h>
#include <rlgl.h>
#include <string>
#include <unordered_map>

namespace {
using V = std::array<float, 3>;
bool viewportGizmoDragActive = false;
constexpr float pi = 3.14159265358979323846f;
struct SkyCache {
  bool checked = false;
  int width = 0, height = 0;
  std::vector<CityWalk::Rgb> pixels;
};
CityWalk::Rgb sample_sky(float x, float y, float z)
{
  static SkyCache cache;
  if (!cache.checked) {
    cache.checked = true;
    const std::filesystem::path folder = "templates/minimal_workspace/assets/hdri";
    std::error_code error;
    if (std::filesystem::exists(folder, error)) {
      for (const auto &entry : std::filesystem::directory_iterator(folder, error)) {
        if (error || !entry.is_regular_file()) continue;
        const std::string extension = entry.path().extension().string();
        if (extension == ".hdr" || extension == ".HDR") {
          std::string message;
          if (!CityWalk::load_radiance_hdr(entry.path().string(), cache.pixels,
                                           cache.width, cache.height, &message))
            std::fprintf(stderr, "Studio HDRI: %s (%s); using procedural twilight sky\n",
                         entry.path().string().c_str(), message.c_str());
          else break;
        } else if (extension == ".png" || extension == ".jpg" || extension == ".jpeg" || extension == ".bmp") {
          Image image = LoadImage(entry.path().string().c_str());
          if (image.data && image.width > 0 && image.height > 0) {
            cache.width = image.width; cache.height = image.height;
            cache.pixels.resize((size_t)cache.width * cache.height);
            for (int py=0;py<cache.height;++py) for (int px=0;px<cache.width;++px) {
              Color c = GetImageColor(image, px, py);
              cache.pixels[(size_t)py*cache.width+px] = {c.r/255.0f,c.g/255.0f,c.b/255.0f};
            }
            UnloadImage(image);
            break;
          }
          if (image.data) UnloadImage(image);
          std::fprintf(stderr, "Studio HDRI: cannot decode panoramic image %s; using procedural twilight sky\n", entry.path().string().c_str());
        }
      }
    }
  }
  return CityWalk::sample_equirectangular(cache.pixels, cache.width, cache.height, x, y, z);
}
struct View {
  ImVec2 center;
  float scale, cy, sy, cp, sp;
  bool perspective = false;
  float cameraDistance = 24.0f;
  float viewportHeight = 600.0f;
  float fovDegrees = 53.0f;

  ImVec2 project(V point, float *depth = nullptr) const {
    float viewDepth = cp * (point[0] * sy + point[2] * cy) + sp * point[1];
    float viewScale = perspective
        ? camera_perspective_scale(viewportHeight, fovDegrees, cameraDistance, viewDepth)
        : scale;
    return project_viewport_point(center, viewScale, cy, sy, cp, sp, point, depth);
  }
};
struct Face { V a, b, c; ImU32 color; V flatNormal{0,0,0}; V shadeCenter{0,0,0}; };
struct DrawFace { ImVec2 a, b, c; float da, db, dc, depth; ImU32 color; bool ground; };
V subtract(V a, V b) { return {a[0]-b[0],a[1]-b[1],a[2]-b[2]}; }
float dot(V a, V b) { return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]; }
V cross(V a, V b) { return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]}; }
V normalized(V a) {
  float length=std::sqrt(dot(a,a));
  return length>0.00001f ? V{a[0]/length,a[1]/length,a[2]/length} : V{0,1,0};
}
ImU32 lit_color(ImU32 base, V normal, float occlusion, const EditorApp &app, V position, const std::vector<Node> &lights)
{
  if (app.shading == ShadingMode::Unlit) return base;
  if (app.shading == ShadingMode::MatCap) {
    float yaw = app.cam.topDown ? 0.0f : app.cam.yaw;
    float pitch = app.cam.topDown ? pi * 0.5f : app.cam.pitch;
    float horizontal = normal[0] * std::cos(yaw) - normal[2] * std::sin(yaw);
    float depth = normal[0] * std::sin(yaw) + normal[2] * std::cos(yaw);
    V viewNormal = {horizontal,
                    std::cos(pitch) * normal[1] - std::sin(pitch) * depth,
                    std::sin(pitch) * normal[1] + std::cos(pitch) * depth};
    auto rgb = matcap_rgb(app.matcapPreset, viewNormal);
    return IM_COL32((int)(rgb[0] * 255.0f), (int)(rgb[1] * 255.0f),
                    (int)(rgb[2] * 255.0f), (base >> 24) & 255);
  }
  const Environment &env = app.doc.environment;
  normal = normalized(normal);
  float elevation = env.sunElevation * pi / 180.0f;
  float azimuth = env.sunAzimuth * pi / 180.0f;
  V sun = normalized({std::cos(elevation) * std::cos(azimuth), std::sin(elevation),
                      std::cos(elevation) * std::sin(azimuth)});
  float direct = std::max(0.0f, dot(normal, sun));
  float skyWeight = std::clamp(normal[1] * 0.5f + 0.5f, 0.0f, 1.0f);
  float ambient[3];
  for (int i = 0; i < 3; ++i)
    ambient[i] = env.groundColor[i] * (1.0f - skyWeight) + env.ambientColor[i] * skyWeight;

  float light[3];
  float surfaceOcclusion = std::clamp(occlusion, 0.35f, 1.0f);
  for (int i = 0; i < 3; ++i)
    light[i] = (ambient[i] * env.ambientIntensity + env.sunColor[i] * env.sunIntensity * direct) * surfaceOcclusion;

  for (const Node &node : lights) {
    V toLight = subtract({node.pos[0], node.pos[1], node.pos[2]}, position);
    float distance = std::sqrt(dot(toLight, toLight));
    V direction = normalized(toLight);
    float attenuation = 1.0f;
    if (node.light.type != "Directional") {
      if (distance >= node.light.range || distance < 0.0001f) continue;
      float falloff = 1.0f - distance / node.light.range;
      attenuation = falloff * falloff;
      if (node.light.type == "Spot") {
        float yaw = node.rot[1] * pi / 180.0f;
        float pitch = node.rot[0] * pi / 180.0f;
        V forward = normalized({std::sin(yaw) * std::cos(pitch), -std::sin(pitch),
                                std::cos(yaw) * std::cos(pitch)});
        float cone = dot(forward, {-direction[0], -direction[1], -direction[2]});
        float edge = std::cos(node.light.spotAngle * pi / 180.0f);
        if (cone <= edge) continue;
        attenuation *= std::clamp((cone - edge) / std::max(0.001f, 1.0f - edge), 0.0f, 1.0f);
      }
    } else {
      float yaw = node.rot[1] * pi / 180.0f;
      float pitch = node.rot[0] * pi / 180.0f;
      direction = normalized({std::sin(yaw) * std::cos(pitch), -std::sin(pitch),
                              std::cos(yaw) * std::cos(pitch)});
    }
    float diffuse = std::max(0.0f, dot(normal, direction));
    for (int i = 0; i < 3; ++i)
      light[i] += node.light.color[i] * node.light.intensity * attenuation * diffuse;
  }

  float yaw = app.cam.topDown ? 0.0f : app.cam.yaw;
  float pitch = app.cam.topDown ? pi * 0.5f : app.cam.pitch;
  V cameraPosition = {app.cam.target[0] + std::sin(yaw) * std::cos(pitch) * app.cam.dist,
                      app.cam.target[1] + std::sin(pitch) * app.cam.dist,
                      app.cam.target[2] + std::cos(yaw) * std::cos(pitch) * app.cam.dist};
  V fromCamera = subtract(position, cameraPosition);
  float cameraDistance = std::sqrt(dot(fromCamera, fromCamera));
  V viewDirection = normalized(subtract(cameraPosition, position));
  float fresnel = std::pow(1.0f - std::clamp(dot(normal, viewDirection), 0.0f, 1.0f), 3.0f);
  for (int i = 0; i < 3; ++i)
    light[i] += fresnel * (i == 2 ? 0.22f : (i == 1 ? 0.16f : 0.12f));
  float exposure = env.exposure;
  float output[3];
  for (int i = 0; i < 3; ++i) {
    float value = ((base >> (i * 8)) & 255) / 255.0f * light[i] * exposure;
    if (env.tonemap == "ACES")
      value = std::clamp((value * (2.51f * value + 0.03f)) /
                         (value * (2.43f * value + 0.59f) + 0.14f), 0.0f, 1.0f);
    else if (env.tonemap == "Reinhard") value = value / (1.0f + value);
    else value = std::clamp(value, 0.0f, 1.0f);
    output[i] = value;
  }
  if (env.fogEnabled && env.fogEnd > env.fogStart) {
    float fog = std::clamp((cameraDistance - env.fogStart) / (env.fogEnd - env.fogStart), 0.0f, 1.0f);
    fog = fog * fog * (3.0f - 2.0f * fog);
    for (int i = 0; i < 3; ++i) output[i] = output[i] * (1.0f - fog) + env.fogColor[i] * fog;
  }
  auto channel = [&](int i) { return (int)(std::clamp(output[i], 0.0f, 1.0f) * 255.0f + 0.5f); };
  return IM_COL32(channel(0), channel(1), channel(2), (base >> 24) & 255);
}
void backdrop(ImDrawList *drawList, ImVec2 position, ImVec2 size, const Environment &env)
{
  // Keep the sky readable without a hard horizon competing with the grid.
  auto color = [](const V &value) {
    return IM_COL32(
        (int)(std::clamp(value[0], 0.0f, 1.0f) * 255.0f),
        (int)(std::clamp(value[1], 0.0f, 1.0f) * 255.0f),
        (int)(std::clamp(value[2], 0.0f, 1.0f) * 255.0f), 255);
  };

  V top = {env.skyTop[0] * 0.42f + 0.055f,
           env.skyTop[1] * 0.42f + 0.075f,
           env.skyTop[2] * 0.42f + 0.095f};
  V middle = {env.skyHorizon[0] * 0.32f + 0.075f,
              env.skyHorizon[1] * 0.32f + 0.095f,
              env.skyHorizon[2] * 0.32f + 0.11f};
  V bottom = {env.groundColor[0] * 0.28f + 0.045f,
              env.groundColor[1] * 0.28f + 0.05f,
              env.groundColor[2] * 0.28f + 0.055f};

  // Equirectangular procedural environment: sample a panoramic direction per
  // strip so the horizon glow and soft dusk lobe move naturally with the view.
  for (int strip = 0; strip < 32; ++strip) {
    const float t = (strip + 0.5f) / 32.0f;
    const float elevation = (0.5f - t) * 1.35f;
    const float y = std::sin(elevation);
    const float y0 = position.y + size.y * strip / 32.0f;
    const float y1 = position.y + size.y * (strip + 1) / 32.0f;
    for (int column = 0; column < 48; ++column) {
      const float azimuth = ((column + 0.5f) / 48.0f - 0.5f) * 2.0f * pi;
      const auto sample = sample_sky(std::cos(elevation) * std::cos(azimuth), y,
                                     std::cos(elevation) * std::sin(azimuth));
      const float x0 = position.x + size.x * column / 48.0f;
      const float x1 = position.x + size.x * (column + 1) / 48.0f;
      drawList->AddRectFilled({x0, y0}, {x1, y1}, color(sample));
    }
  }
  (void)top; (void)middle; (void)bottom;
}

ImU32 shade_primitive_face(ImU32 base, V normal)
{
  const V keyLight = normalized({-0.45f, 0.82f, 0.35f});
  float diffuse = std::max(0.0f, dot(normalized(normal), keyLight));
  float intensity = 0.46f + diffuse * 0.54f;
  auto channel = [&](int shift) {
    return (int)std::clamp(((base >> shift) & 255) * intensity, 0.0f, 255.0f);
  };
  return IM_COL32(channel(0), channel(8), channel(16), (base >> 24) & 255);
}

V transform(V v, const Node &n)
{
  for (int i = 0; i < 3; ++i) v[i] *= n.scale[i];
  for (int axis = 0; axis < 3; ++axis) {
    float r = n.rot[axis] * pi / 180, c = std::cos(r), s = std::sin(r);
    int a = (axis + 1) % 3, b = (axis + 2) % 3;
    float x = v[a], y = v[b]; v[a] = x * c - y * s; v[b] = x * s + y * c;
  }
  for (int i = 0; i < 3; ++i) v[i] += n.pos[i];
  return v;
}
void add_box(std::vector<Face> &faces, V lo, V hi, ImU32 color)
{
  V p[8];
  for (int i = 0; i < 8; ++i) p[i] = {i & 1 ? hi[0] : lo[0], i & 2 ? hi[1] : lo[1], i & 4 ? hi[2] : lo[2]};
  const int quads[][4] = {{0,1,3,2},{4,6,7,5},{0,4,5,1},{2,3,7,6},{0,2,6,4},{1,5,7,3}};
  for (auto &q : quads) {
    V normal = normalized(cross(subtract(p[q[1]], p[q[0]]), subtract(p[q[2]], p[q[0]])));
    V center={(p[q[0]][0]+p[q[1]][0]+p[q[2]][0]+p[q[3]][0])*0.25f,
              (p[q[0]][1]+p[q[1]][1]+p[q[2]][1]+p[q[3]][1])*0.25f,
              (p[q[0]][2]+p[q[1]][2]+p[q[2]][2]+p[q[3]][2])*0.25f};
    faces.push_back({p[q[0]],p[q[1]],p[q[2]],color,normal,center});
    faces.push_back({p[q[0]],p[q[2]],p[q[3]],color,normal,center});
  }
}
V sphere(float lat, float lon, bool capsule)
{
  float c = std::cos(lat);
  return {0.7f*c*std::cos(lon), 0.7f*std::sin(lat) + (capsule ? (lat >= 0 ? 0.5f : -0.5f) : 0),
          0.7f*c*std::sin(lon)};
}
std::vector<Face> proxy(const Node &n)
{
  std::vector<Face> f;
  auto rgba=n.useColor ? n.color : studio_material(n.material).rgba;
  if (!n.useColor && n.material=="default") {
    if (n.type=="Light") rgba=studio_material("warm_light").rgba;
    if (n.type=="Camera") rgba=studio_material("cool_light").rgba;
  }
  auto byte=[](float v) { return (int)(std::clamp(v,0.0f,1.0f)*255+0.5f); };
  ImU32 col=IM_COL32(byte(rgba[0]),byte(rgba[1]),byte(rgba[2]),byte(rgba[3]));
  if (n.type == "Sphere" || n.type == "Capsule" || n.type == "Light") {
    for (int y = 0; y < 10; ++y) for (int x = 0; x < 16; ++x) {
      float a = -pi/2 + pi*y/10, b = -pi/2 + pi*(y+1)/10, u = 2*pi*x/16, v = 2*pi*(x+1)/16;
      V p = sphere(a,u,n.type == "Capsule"), q = sphere(a,v,n.type == "Capsule");
      V r = sphere(b,v,n.type == "Capsule"), s = sphere(b,u,n.type == "Capsule");
      f.push_back({p,q,r,col}); f.push_back({p,r,s,col});
    }
  } else if (n.type == "Plane") {
    f.push_back({{-1,0,-1},{1,0,-1},{1,0,1},col});
    f.push_back({{-1,0,-1},{1,0,1},{-1,0,1},col});
  } else if (n.type == "Marker") {
    add_box(f, {-0.12f,-0.12f,-0.12f}, {0.12f,0.12f,0.12f}, col);
  } else if (n.type == "Camera") {
    add_box(f, {-0.65f,-0.45f,-0.5f}, {0.65f,0.45f,0.5f}, col);
    V p[] = {{-0.7f,-0.5f,1},{0.7f,-0.5f,1},{0.7f,0.5f,1},{-0.7f,0.5f,1}};
    for (int i = 0; i < 4; ++i) f.push_back({{0,0,0.4f},p[i],p[(i+1)%4],col});
  } else if (n.type == "Mesh" && !n.assetPath.empty()) {
    static std::unordered_map<std::string, GltfModel> cache;
    auto found=cache.find(n.assetPath);
    if(found==cache.end()) { GltfModel model; std::string error; if(load_glb(n.assetPath,model,&error)) found=cache.emplace(n.assetPath,std::move(model)).first; }
    if(found!=cache.end()) for(const auto &mesh:found->second.meshes) {
      auto color=[&]() { return IM_COL32(byte(rgba[0]*mesh.baseColor[0]),byte(rgba[1]*mesh.baseColor[1]),byte(rgba[2]*mesh.baseColor[2]),byte(rgba[3]*mesh.baseColor[3])); }();
      for(size_t i=0;i+2<mesh.indices.size();i+=3) {
        V points[3]; V normal{0,0,0};
        for(int k=0;k<3;++k) { const auto &v=mesh.positions[mesh.indices[i+k]]; for(int axis=0;axis<3;++axis) { float center=(found->second.boundsMin[axis]+found->second.boundsMax[axis])*0.5f; float half=std::max(0.0001f,(found->second.boundsMax[axis]-found->second.boundsMin[axis])*0.5f); points[k][axis]=(v[axis]-center)/half*0.7f; } }
        const auto &sourceNormal=mesh.normals[mesh.indices[i]]; normal={sourceNormal[0],sourceNormal[1],sourceNormal[2]};
        f.push_back({points[0],points[1],points[2],color,normalized(normal)});
      }
    }
  } else if (n.type == "Box" || n.type == "Mesh") {
    add_box(f, {-0.7f,-0.7f,-0.7f}, {0.7f,0.7f,0.7f}, col);
  }
  return f;
}
float terrain_height(const EditorApp &app, int x, int z)
{
  x = std::clamp(x, 0, EditorApp::HM_SIZE-1); z = std::clamp(z, 0, EditorApp::HM_SIZE-1);
  return (app.doc.height[z*EditorApp::HM_SIZE+x] - 0.5f)*12;
}
V terrain_point(const EditorApp &app, int x, int z)
{
  return {(x-31.5f)*0.5f, terrain_height(app,x,z), (z-31.5f)*0.5f};
}
float segment_distance(ImVec2 p, ImVec2 a, ImVec2 b)
{
  float x=b.x-a.x,y=b.y-a.y, d=x*x+y*y;
  float t=d > 0.01f ? std::clamp(((p.x-a.x)*x+(p.y-a.y)*y)/d,0.0f,1.0f) : 0;
  return std::hypot(p.x-a.x-t*x,p.y-a.y-t*y);
}
bool show_helper(const EditorApp &app, const Node &n)
{
  if (!app.cam.topDown || n.id==app.selected) return true;
  return !(n.type=="Camera" && n.tags.find("preview")!=std::string::npos) &&
         !(n.type=="Light" && n.tags.find("fill")!=std::string::npos);
}
bool ground_material(const Node &n)
{
  return n.type=="Plane" || n.tags.find("ground")!=std::string::npos ||
    n.material=="floor" || n.material=="stone_tile" ||
    n.material=="courtyard_stone" || n.material=="cobble" || n.material=="water";
}
bool casts_shadow(const Node &n)
{
  return !ground_material(n) && n.type!="Light" && std::fabs(n.scale[1])>=0.35f &&
    n.tags.find("wall")==std::string::npos && n.tags.find("architecture")==std::string::npos;
}
void queue_face(std::vector<DrawFace> &out, const View &v, V a, V b, V c, ImU32 col, bool ground=false)
{
  float da,db,dc;
  ImVec2 pa=v.project(a,&da), pb=v.project(b,&db), pc=v.project(c,&dc);
  // Smaller view-depth values are farther away. Each triangle is sorted
  // back-to-front; tagged ground is kept beneath the contact-shadow pass.
  out.push_back({pa,pb,pc,da,db,dc,(da+db+dc)/3,col,ground});
}
template <class Project>
int draw_gizmo(ImDrawList *dl, Project project, V origin, TransformMode mode, ImVec2 mouse,
               int active, float scale, ImVec2 &direction)
{
  const ImU32 colors[]={IM_COL32(235,85,95,255),IM_COL32(100,220,120,255),IM_COL32(90,150,240,255)};
  struct Line { ImVec2 a,b; };
  std::vector<Line> lines[3];
  std::vector<Face> tips[3];
  V axes[3]={{1,0,0},{0,1,0},{0,0,1}};
  float length=65.0f/scale, radius=7.0f/scale;
  auto add=[](V a,V b,float f) { return V{a[0]+b[0]*f,a[1]+b[1]*f,a[2]+b[2]*f}; };
  int hit=-1;
  float nearest=9;
  std::array<float, 3> axisDistances{100000.0f, 100000.0f, 100000.0f};
  for (int axis=0;axis<3;++axis) {
    if (mode==TransformMode::Rotate) {
      ImVec2 prev{};
      for (int j=0;j<=64;++j) {
        float a=2*pi*j/64;
        V v=origin;
        v[(axis+1)%3]+=length*std::cos(a);
        v[(axis+2)%3]+=length*std::sin(a);
        ImVec2 p=project(v);
        if (j) lines[axis].push_back({prev,p});
        prev=p;
      }
    } else {
      V tip=add(origin,axes[axis],length);
      lines[axis].push_back({project(origin),project(tip)});
      if (mode==TransformMode::Scale) {
        V lo={tip[0]-radius,tip[1]-radius,tip[2]-radius};
        V hi={tip[0]+radius,tip[1]+radius,tip[2]+radius};
        add_box(tips[axis],lo,hi,colors[axis]);
      } else {
        V base=add(origin,axes[axis],length-radius*2.7f);
        V end=add(origin,axes[axis],length+radius);
        for (int j=0;j<12;++j) {
          auto rim=[&](float a) {
            V v=base;
            v[(axis+1)%3]+=radius*std::cos(a);
            v[(axis+2)%3]+=radius*std::sin(a);
            return v;
          };
          tips[axis].push_back({rim(2*pi*j/12),rim(2*pi*(j+1)/12),end,colors[axis]});
        }
      }
    }
    for (const auto &line:lines[axis]) {
      if (mode!=TransformMode::Rotate &&
          std::hypot(mouse.x-line.a.x,mouse.y-line.a.y)<10) continue;
      float d=segment_distance(mouse,line.a,line.b);
      axisDistances[axis] = std::min(axisDistances[axis], d);
      if (d<nearest) {
        nearest=d; hit=axis;
        if (mode==TransformMode::Rotate) {
          float dx=line.b.x-line.a.x,dy=line.b.y-line.a.y, len=std::max(0.01f,std::hypot(dx,dy));
          direction={dx/len,dy/len};
        } else {
          ImVec2 a=project(origin), b=project(add(origin,axes[axis],1));
          direction={b.x-a.x,b.y-a.y};
        }
      }
    }
  }
  hit = gizmo_hit_axis(axisDistances, 9.0f);
  for (int axis=0;axis<3;++axis) {
    bool lit=axis==active || (active<0 && axis==hit);
    ImU32 col=lit?IM_COL32(255,225,125,255):colors[axis];
    for (const auto &line:lines[axis]) dl->AddLine(line.a,line.b,col,lit?4:2.5f);
    for (const Face &f:tips[axis]) {
      V normal=cross(subtract(f.b,f.a),subtract(f.c,f.a));
      dl->AddTriangleFilled(project(f.a),project(f.b),project(f.c),col);
    }
  }
  return hit;
}

template <class Project>
void draw_spatial_animation_overlay(EditorApp &app, ImDrawList *drawList, Project project)
{
  for (const Node &node : app.doc.nodes) {
    bool hasAnimation = !node.keys[0].empty() || !node.keys[1].empty() ||
                        !node.keys[2].empty();
    if (!node.visible || !hasAnimation) continue;

    Node current = app.preview_node_at(node, app.animTime);
    ImVec2 joint = project({current.pos[0], current.pos[1], current.pos[2]});
    const Node *parent = app.doc.find(node.parent);
    if (parent && parent->id != node.id) {
      Node parentPose = app.preview_node_at(*parent, app.animTime);
      ImVec2 parentPoint = project({parentPose.pos[0], parentPose.pos[1], parentPose.pos[2]});
      drawList->AddLine(parentPoint, joint, IM_COL32(120, 190, 220, 210), 2.0f);
      drawList->AddCircleFilled(parentPoint, 3.5f, IM_COL32(120, 190, 220, 240), 10);
    }
    drawList->AddCircleFilled(joint, 5.0f, IM_COL32(130, 220, 235, 255), 12);
    drawList->AddCircle(joint, 7.0f, IM_COL32(25, 35, 42, 255), 12, 1.5f);

    const auto &positionKeys = node.keys[0];
    if (positionKeys.size() > 1) {
      float firstTime = positionKeys.front().time;
      float lastTime = positionKeys.back().time;
      Node firstPose = app.preview_node_at(node, firstTime);
      ImVec2 previous = project({firstPose.pos[0], firstPose.pos[1], firstPose.pos[2]});
      for (int sample = 1; sample <= 32; ++sample) {
        float time = firstTime + (lastTime - firstTime) * sample / 32.0f;
        Node pose = app.preview_node_at(node, time);
        ImVec2 point = project({pose.pos[0], pose.pos[1], pose.pos[2]});
        drawList->AddLine(previous, point, IM_COL32(255, 220, 155, 190), 1.8f);
        previous = point;
      }
    }
  }

  const Node *selected = app.doc.find(app.selected);
  if (selected && (!selected->keys[0].empty() || !selected->keys[1].empty() ||
                   !selected->keys[2].empty())) {
    for (const Notify &event : app.doc.events) {
      Node pose = app.preview_node_at(*selected, event.time);
      ImVec2 point = project({pose.pos[0], pose.pos[1], pose.pos[2]});
      drawList->AddCircleFilled(point, 6.0f, IM_COL32(205, 125, 245, 255), 12);
      drawList->AddText({point.x + 8, point.y - 18}, IM_COL32(230, 185, 255, 255),
                        event.name.c_str());
    }
  }

  for (const Node &node : app.doc.nodes) {
    if (!node.visible) continue;
    bool socket = node.tags.find("socket") != std::string::npos;
    for (const auto &property : node.props)
      socket = socket || property.first == "socket";
    if (!socket) continue;

    Node pose = app.preview_node(node);
    ImVec2 point = project({pose.pos[0], pose.pos[1], pose.pos[2]});
    drawList->AddCircle(point, 8.0f, IM_COL32(255, 190, 90, 255), 4, 2.0f);
    drawList->AddText({point.x + 10, point.y - 8}, IM_COL32(255, 210, 150, 255),
                      node.name.c_str());
  }
}
}

void draw_viewport_canvas(EditorApp &app, bool landscape)
{
  ImVec2 pos=ImGui::GetCursorScreenPos(), size=ImGui::GetContentRegionAvail();
  if (size.x < 20 || size.y < 20) return;
  app.viewportMin = pos;
  app.viewportMax = {pos.x + size.x, pos.y + size.y};
  // The canvas is an explicit hit target. ImGui's WantCaptureMouse is expected
  // to be true here; this item owns camera gestures, not the floating window.
  ImGui::SetNextItemAllowOverlap();
  ImGui::InvisibleButton("viewport_canvas", size,
      ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight |
      ImGuiButtonFlags_MouseButtonMiddle);
  bool hovered = ImGui::IsItemHovered();
  bool active = ImGui::IsItemActive();
  ImGuiIO &io = ImGui::GetIO();
  if (!io.MouseDown[ImGuiMouseButton_Left]) viewportGizmoDragActive = false;
  bool otherWindowHovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow) &&
                            !ImGui::IsWindowHovered();
  CameraInputState input;
  input.canvasHovered = hovered;
  input.canvasActive = active;
  input.viewportFocused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
  input.otherWindowHovered = otherWindowHovered;
  input.wantTextInput = io.WantTextInput;
  input.wantCaptureMouse = io.WantCaptureMouse;
  input.leftDown = ImGui::IsMouseDown(ImGuiMouseButton_Left);
  input.rightDown = ImGui::IsMouseDown(ImGuiMouseButton_Right);
  input.middleDown = ImGui::IsMouseDown(ImGuiMouseButton_Middle);
  input.altDown = io.KeyAlt;
  input.shiftDown = io.KeyShift;
  input.hasWheel = io.MouseWheel != 0.0f;
  CameraInputActions actions = camera_input_actions(input);
  if (app.playing && hovered && ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
    app.cam.yaw -= io.MouseDelta.x * 0.0045f;
    app.cam.pitch = std::clamp(app.cam.pitch - io.MouseDelta.y * 0.0045f, -1.25f, 1.25f);
  }
  if (gizmo_drag_blocks_camera(viewportGizmoDragActive)) {
    actions.orbit = actions.pan = actions.zoomDrag = actions.wheelZoom = false;
    actions.keyboardInput = actions.fly = false;
  }

  ImVec2 mouse = ImGui::GetMousePos();
  if (!app.playing && !app.cam.topDown && actions.orbit &&
      (ImGui::IsMouseDragging(ImGuiMouseButton_Right) ||
       (input.leftDown && input.altDown && ImGui::IsMouseDragging(ImGuiMouseButton_Left)))) {
    ImVec2 drag = io.MouseDelta;
    auto orbit = camera_orbit_delta(app.cam.yaw, app.cam.pitch, drag.x, drag.y);
    app.cam.yaw = orbit[0];
    app.cam.pitch = orbit[1];
  }

  if (!app.playing && actions.fly) {
    float forward = (ImGui::IsKeyDown(ImGuiKey_W) ? 1.0f : 0.0f) -
                    (ImGui::IsKeyDown(ImGuiKey_S) ? 1.0f : 0.0f);
    float right = (ImGui::IsKeyDown(ImGuiKey_D) ? 1.0f : 0.0f) -
                  (ImGui::IsKeyDown(ImGuiKey_A) ? 1.0f : 0.0f);
    float vertical = (ImGui::IsKeyDown(ImGuiKey_E) ? 1.0f : 0.0f) -
                     (ImGui::IsKeyDown(ImGuiKey_Q) ? 1.0f : 0.0f);
    auto movement = camera_fly_delta(app.cam.yaw, app.cam.pitch, app.cam.flySpeed,
        forward, right, vertical, io.DeltaTime, io.KeyShift);
    for (int axis = 0; axis < 3; ++axis) app.cam.target[axis] += movement[axis];
  } else if (!app.playing && actions.keyboardInput && !input.rightDown) {
    float forward = (ImGui::IsKeyDown(ImGuiKey_W) ? 1.0f : 0.0f) -
                    (ImGui::IsKeyDown(ImGuiKey_S) ? 1.0f : 0.0f);
    float right = (ImGui::IsKeyDown(ImGuiKey_D) ? 1.0f : 0.0f) -
                  (ImGui::IsKeyDown(ImGuiKey_A) ? 1.0f : 0.0f);
    float vertical = (ImGui::IsKeyDown(ImGuiKey_E) ? 1.0f : 0.0f) -
                     (ImGui::IsKeyDown(ImGuiKey_Q) ? 1.0f : 0.0f);
    auto movement = camera_fly_delta(app.cam.yaw, app.cam.pitch, app.cam.flySpeed,
        forward, right, vertical, io.DeltaTime, io.KeyShift);
    for (int axis = 0; axis < 3; ++axis) app.cam.target[axis] += movement[axis];
  }

  if (actions.pan && (ImGui::IsMouseDragging(ImGuiMouseButton_Middle) ||
      (input.leftDown && input.altDown && input.shiftDown &&
       ImGui::IsMouseDragging(ImGuiMouseButton_Left)))) {
    ImVec2 drag = io.MouseDelta;
    float halfFov = app.cam.fov * pi / 360.0f;
    float focalLength = size.y / (2.0f * std::tan(halfFov));
    float unitsPerPixel = app.cam.dist / focalLength;
    auto movement = camera_pan_delta(app.cam.yaw, app.cam.pitch, unitsPerPixel,
                                     drag.x, drag.y);
    for (int axis = 0; axis < 3; ++axis) app.cam.target[axis] += movement[axis];
  }

  if (actions.zoomDrag && ImGui::IsMouseDragging(ImGuiMouseButton_Right)) {
    ImVec2 drag = io.MouseDelta;
    app.cam.dist = camera_zoom_distance(app.cam.dist, -drag.y * 0.08f);
  }
  if (actions.wheelZoom) {
    app.cam.dist = camera_zoom_distance(app.cam.dist, io.MouseWheel);
  }
  float fovScale = 53.0f / std::max(20.0f, app.cam.fov);
  float viewScale=app.cam.topDown
    ? std::min(size.x/(app.cam.dist*1.5f),size.y/app.cam.dist)
    : std::clamp(size.x/(app.cam.dist*1.5f),4.0f,90.0f) * fovScale;
  View view{{pos.x+size.x/2,pos.y+size.y/2},viewScale,
            app.cam.topDown?1.0f:std::cos(app.cam.yaw),app.cam.topDown?0.0f:std::sin(app.cam.yaw),
            app.cam.topDown?0.0f:std::cos(app.cam.pitch),app.cam.topDown?1.0f:std::sin(app.cam.pitch),
            app.perspectiveView && !app.cam.topDown, app.cam.dist, size.y, app.cam.fov};
  if (landscape) {
    float span = std::fabs(view.cy) + std::fabs(view.sy);
    float fit = std::min(size.x * 0.85f / (32 * span),
                         size.y * 0.85f / (32 * view.sp * span + 6 * view.cp));
    view.scale = fit * 24.0f / app.cam.dist;
  }
  auto project = [&](V v, float *d=nullptr) {
    for (int i=0;i<3;++i) v[i]-=app.cam.target[i];
    return view.project(v,d);
  };
  if (app.selected == 0) {
    app.contextAnchor = {pos.x + size.x * 0.5f, pos.y + 28.0f};
  } else if (const Node *selected = app.doc.find(app.selected)) {
    Node preview = app.preview_node(*selected);
    app.contextAnchor = project({preview.pos[0], preview.pos[1], preview.pos[2]});
  }
  std::vector<Node> lights;
  for (const Node &source : app.doc.nodes)
    if (source.visible && source.type == "Light") lights.push_back(app.preview_node(source));

  ImDrawList *dl=ImGui::GetWindowDrawList();
  dl->PushClipRect(pos,{pos.x+size.x,pos.y+size.y},true);
  if (app.cam.topDown) {
    const auto &sky = app.doc.environment.skyHorizon;
    dl->AddRectFilled(pos,{pos.x+size.x,pos.y+size.y},
      IM_COL32((int)(sky[0]*255),(int)(sky[1]*255),(int)(sky[2]*255),255));
  }
  else backdrop(dl,pos,size,app.doc.environment);
  std::vector<DrawFace> faces;
  const bool cityWalkScene = std::strstr(app.scenePath, "city_walk_test") != nullptr;
  const bool drawReferenceGrid = app.showGrid && !app.playing && !cityWalkScene;
  if (landscape) {
    for (int z=0;z<63;++z) for (int x=0;x<63;++x) {
      V a=terrain_point(app,x,z), b=terrain_point(app,x+1,z), c=terrain_point(app,x+1,z+1), d=terrain_point(app,x,z+1);
      V normal=normalized(cross(subtract(d,a),subtract(b,a)));
      if (normal[1]<0) for (float &v:normal) v=-v;
      float neighbor=(terrain_height(app,x-1,z)+terrain_height(app,x+1,z)+
                      terrain_height(app,x,z-1)+terrain_height(app,x,z+1))*0.25f;
      float ao=1.0f-std::clamp((neighbor-a[1])*1.5f,0.0f,0.35f);
      float paint=app.doc.layer[z*64+x];
      ImU32 base=IM_COL32(100,153*(1-paint*0.4f),110+paint*110,255);
      V center = {(a[0]+b[0]+c[0]+d[0])*0.25f,
                  (a[1]+b[1]+c[1]+d[1])*0.25f,
                  (a[2]+b[2]+c[2]+d[2])*0.25f};
      ImU32 col=lit_color(base,normal,ao,app,center,lights);
      queue_face(faces,view,{a[0]-app.cam.target[0],a[1]-app.cam.target[1],a[2]-app.cam.target[2]},
        {b[0]-app.cam.target[0],b[1]-app.cam.target[1],b[2]-app.cam.target[2]},
        {c[0]-app.cam.target[0],c[1]-app.cam.target[1],c[2]-app.cam.target[2]},col);
      queue_face(faces,view,{a[0]-app.cam.target[0],a[1]-app.cam.target[1],a[2]-app.cam.target[2]},
        {c[0]-app.cam.target[0],c[1]-app.cam.target[1],c[2]-app.cam.target[2]},
        {d[0]-app.cam.target[0],d[1]-app.cam.target[1],d[2]-app.cam.target[2]},col);
    }
  } else {
    if (drawReferenceGrid) {
    float gridX=std::floor(app.cam.target[0]/2)*2, gridZ=std::floor(app.cam.target[2]/2)*2;
    for (int i=-36;i<=36;++i) for (int j=-36;j<36;++j) {
      auto gridLine=[&](V a,V b) {
        float dx=(a[0]+b[0])*0.5f-app.cam.target[0], dz=(a[2]+b[2])*0.5f-app.cam.target[2];
        float distance = std::hypot(dx, dz);
        float fade = std::clamp(1.0f - distance / 42.0f, 0.0f, 1.0f);
        fade = fade * fade * (3.0f - 2.0f * fade);
        if (app.cam.topDown) {
          bool major=(int)std::round(a[0])%5==0 && a[0]==b[0] ||
                     (int)std::round(a[2])%5==0 && a[2]==b[2];
          dl->AddLine(project(a),project(b),IM_COL32(125,140,148,major?85:42),1);
        } else if (fade>0) {
          bool major = (std::fabs(a[0] - std::round(a[0] / 5.0f) * 5.0f) < 0.01f &&
                        std::fabs(a[0] - b[0]) < 0.01f) ||
                       (std::fabs(a[2] - std::round(a[2] / 5.0f) * 5.0f) < 0.01f &&
                        std::fabs(a[2] - b[2]) < 0.01f);
          float fadeStrength = fade * (0.25f + 0.75f * fade);
          int alpha = (int)((major ? 88.0f : 18.0f) * fadeStrength);
          dl->AddLine(project(a), project(b), IM_COL32(174,192,204,alpha),
                      major ? 1.1f : 0.65f);
        }
      };
      gridLine({gridX+i,0,gridZ+j},{gridX+i,0,gridZ+j+1});
      gridLine({gridX+j,0,gridZ+i},{gridX+j+1,0,gridZ+i});
    }
    }
    for (const Node &base:app.doc.nodes) {
      if (!base.visible || !show_helper(app,base)) continue;
      Node n=app.preview_node(base);
      for (const Face &f:proxy(n)) {
        V a=transform(f.a,n),b=transform(f.b,n),c=transform(f.c,n);
        for (int i=0;i<3;++i) { a[i]-=app.cam.target[i]; b[i]-=app.cam.target[i]; c[i]-=app.cam.target[i]; }
        const bool flatQuad = dot(f.flatNormal,f.flatNormal)>0.5f;
        V normal=flatQuad ? f.flatNormal : cross(subtract(b,a),subtract(c,a));
        V center=flatQuad ? f.shadeCenter : V{(f.a[0]+f.b[0]+f.c[0])/3,
                  (f.a[1]+f.b[1]+f.c[1])/3,(f.a[2]+f.b[2]+f.c[2])/3};
        center=transform(center,n);
        for(int axis=0;axis<3;++axis) center[axis]-=app.cam.target[axis];
        if (dot(normal,center)<0 || (n.type=="Plane" && normal[1]<0))
          for (float &v:normal) v=-v;
        // Closed proxies are opaque. Rear faces can otherwise sort in front of
        // a neighboring wall at a corner and produce a long diagonal sliver.
        V towardCamera=app.cam.topDown ? V{0,1,0} : V{view.sy*view.cp,view.sp,view.cy*view.cp};
        if (n.type!="Plane" && dot(normal,towardCamera)<=0.000001f) continue;
        float groundAO=0.82f+0.18f*std::clamp((center[1]+n.pos[1]+0.7f)/1.4f,0.0f,1.0f);
        V worldCenter = center;
        ImU32 col=lit_color(f.color,normal,groundAO,app,worldCenter,lights);
        if (n.type == "Box" || n.type == "Mesh" || n.type == "Marker")
          col = shade_primitive_face(col, normal);
        queue_face(faces,view,a,b,c,col,ground_material(n));
      }
    }
  }
  std::stable_sort(faces.begin(),faces.end(),[](const DrawFace &a,const DrawFace &b){
    if (a.ground != b.ground) return a.ground;
    return a.depth < b.depth;
  });
  ImDrawListFlags savedFlags = dl->Flags;
  dl->Flags &= ~ImDrawListFlags_AntiAliasedFill;
  auto drawFace=[&](const DrawFace &f) {
    if (app.shading != ShadingMode::Wireframe)
      dl->AddTriangleFilled(f.a,f.b,f.c,f.color);
    if ((landscape && app.terrainWire) || app.shading == ShadingMode::Wireframe)
      dl->AddTriangle(f.a,f.b,f.c,IM_COL32(170,190,205,175),0.9f);
  };
  size_t firstObject = 0;
  if (cityWalkScene && app.shading != ShadingMode::Wireframe) {
    const int rasterWidth = std::clamp((int)size.x, 1, 1600);
    const int rasterHeight = std::clamp((int)size.y, 1, 1000);
    std::vector<Color> pixels((size_t)rasterWidth * rasterHeight, Color{0,0,0,0});
    std::vector<float> depthBuffer((size_t)rasterWidth * rasterHeight, -1.0e30f);
    auto depthKey = [&](float depth) {
      return app.perspectiveView && !app.cam.topDown
          ? 1.0f / std::max(0.001f, app.cam.dist - depth) : depth;
    };
    for (const DrawFace &face : faces) {
      // Perspective projection has a camera plane at viewDepth == distance.
      // Discard triangles crossing/behind it rather than clamping their scale;
      // clamping makes rear buildings explode into long diagonal screen slivers.
      if (app.perspectiveView && !app.cam.topDown &&
          (face.da >= app.cam.dist - 0.05f || face.db >= app.cam.dist - 0.05f ||
           face.dc >= app.cam.dist - 0.05f)) continue;
      const float ax=face.a.x-pos.x, ay=face.a.y-pos.y;
      const float bx=face.b.x-pos.x, by=face.b.y-pos.y;
      const float cx=face.c.x-pos.x, cy=face.c.y-pos.y;
      const float area=(bx-ax)*(cy-ay)-(by-ay)*(cx-ax);
      if (std::fabs(area)<0.0001f) continue;
      const int minX=std::clamp((int)std::floor(std::min({ax,bx,cx})),0,rasterWidth-1);
      const int maxX=std::clamp((int)std::ceil(std::max({ax,bx,cx})),0,rasterWidth-1);
      const int minY=std::clamp((int)std::floor(std::min({ay,by,cy})),0,rasterHeight-1);
      const int maxY=std::clamp((int)std::ceil(std::max({ay,by,cy})),0,rasterHeight-1);
      const float za=depthKey(face.da), zb=depthKey(face.db), zc=depthKey(face.dc);
      const Color color={(unsigned char)(face.color&255), (unsigned char)((face.color>>8)&255),
                         (unsigned char)((face.color>>16)&255), (unsigned char)((face.color>>24)&255)};
      for (int py=minY;py<=maxY;++py) for (int px=minX;px<=maxX;++px) {
        const float x=px+0.5f, y=py+0.5f;
        const float wa=((bx-x)*(cy-y)-(by-y)*(cx-x))/area;
        const float wb=((cx-x)*(ay-y)-(cy-y)*(ax-x))/area;
        const float wc=1.0f-wa-wb;
        if (wa < -0.0001f || wb < -0.0001f || wc < -0.0001f) continue;
        const float depth=wa*za+wb*zb+wc*zc;
        const size_t index=(size_t)py*rasterWidth+px;
        if (depth <= depthBuffer[index]) continue;
        depthBuffer[index]=depth; pixels[index]=color;
      }
    }
    static unsigned int cityTexture=0;
    static int textureWidth=0, textureHeight=0;
    if (cityTexture && (textureWidth!=rasterWidth || textureHeight!=rasterHeight)) {
      rlUnloadTexture(cityTexture); cityTexture=0;
    }
    if (!cityTexture) {
      cityTexture=rlLoadTexture(pixels.data(),rasterWidth,rasterHeight,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8,1);
      textureWidth=rasterWidth; textureHeight=rasterHeight;
    } else rlUpdateTexture(cityTexture,0,0,rasterWidth,rasterHeight,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8,pixels.data());
    if (cityTexture) dl->AddImage((ImTextureID)(intptr_t)cityTexture,pos,{pos.x+size.x,pos.y+size.y});
  } else {
    while (firstObject < faces.size() && faces[firstObject].ground) drawFace(faces[firstObject++]);
  }
  if (drawReferenceGrid && app.cam.topDown && !landscape) {
    float gx=std::floor(app.cam.target[0]), gz=std::floor(app.cam.target[2]);
    for (int i=-30;i<=30;++i) {
      ImU32 col=IM_COL32(150,165,172,(i%5==0)?58:27);
      dl->AddLine(project({gx+i,0,gz-30}),project({gx+i,0,gz+30}),col,1);
      dl->AddLine(project({gx-30,0,gz+i}),project({gx+30,0,gz+i}),col,1);
    }
  }
  if (!landscape && !cityWalkScene) {
    dl->AddLine(project({-8,0,0}), project({8,0,0}), IM_COL32(196,116,112,72), 1.25f);
    dl->AddLine(project({0,0,-8}), project({0,0,8}), IM_COL32(112,158,205,72), 1.25f);
    // A single feathered footprint per eligible object, drawn over the floor.
    ImVec2 uv=ImGui::GetFontTexUvWhitePixel();
    for (const Node &base:app.doc.nodes) {
      if (!base.visible || !casts_shadow(base) || proxy(base).empty()) continue;
      Node n=app.preview_node(base);
      float h=std::max(0.0f,n.pos[1]);
      float shadowAlpha = contact_shadow_alpha(h);
      float rx=contact_shadow_footprint(n.scale[0]);
      float rz=contact_shadow_footprint(n.scale[2]);
      ImVec2 center=project({n.pos[0]+h*0.20f,0.012f,n.pos[2]-h*0.15f});
      for (int k=0;k<24;++k) {
        auto edge=[&](float a) {
          float x=std::cos(a)*rx*1.25f,z=std::sin(a)*rz*1.25f;
          float r=n.rot[1]*pi/180, c=std::cos(r),s=std::sin(r);
          return project({n.pos[0]+h*0.20f+x*c+z*s,0.012f,n.pos[2]-h*0.15f-x*s+z*c});
        };
        dl->PrimReserve(3,3);
        dl->PrimVtx(center,uv,IM_COL32(8,13,17,(int)shadowAlpha));
        dl->PrimVtx(edge(2*pi*k/24),uv,IM_COL32(8,13,17,0));
        dl->PrimVtx(edge(2*pi*(k+1)/24),uv,IM_COL32(8,13,17,0));
      }
    }
  }
  if (!landscape) {
    ImVec2 uv=ImGui::GetFontTexUvWhitePixel();
    for (const Node &n:app.doc.nodes) {
      if (!n.visible || n.type!="Light" || !show_helper(app,n)) continue;
      auto color=n.useColor?n.color:studio_material(n.material=="default"?"warm_light":n.material).rgba;
      auto byte=[](float v) { return (int)(std::clamp(v,0.0f,1.0f)*255); };
      ImVec2 p=project({n.pos[0],n.pos[1],n.pos[2]});
      float radius=n.material=="accent"?22.0f:12.0f;
      for (int k=0;k<20;++k) {
        auto rim=[&](int j) { float a=2*pi*j/20; return ImVec2{p.x+radius*std::cos(a),p.y+radius*std::sin(a)}; };
        dl->PrimReserve(3,3);
        dl->PrimVtx(p,uv,IM_COL32(byte(color[0]),byte(color[1]),byte(color[2]),85));
        dl->PrimVtx(rim(k),uv,IM_COL32(byte(color[0]),byte(color[1]),byte(color[2]),0));
        dl->PrimVtx(rim(k+1),uv,IM_COL32(byte(color[0]),byte(color[1]),byte(color[2]),0));
      }
    }
  }
  if (!cityWalkScene || app.shading == ShadingMode::Wireframe)
    for (size_t i=firstObject;i<faces.size();++i) drawFace(faces[i]);
  dl->Flags = savedFlags;
  if (!landscape) {
    for (const Node &base : app.doc.nodes) {
      if (!base.visible || (base.type != "Box" && base.type != "Mesh" && base.type != "Marker")) continue;
      Node pose = app.preview_node(base);
      const float half = pose.type == "Marker" ? 0.12f : 0.7f;
      V corners[8];
      for (int index = 0; index < 8; ++index) {
        V local = {index & 1 ? half : -half, index & 2 ? half : -half,
                   index & 4 ? half : -half};
        corners[index] = transform(local, pose);
      }
      const int faceIndices[6][4] = {
          {0, 1, 3, 2}, {4, 6, 7, 5}, {0, 4, 5, 1},
          {2, 3, 7, 6}, {0, 2, 6, 4}, {1, 5, 7, 3}};
      const V towardCamera = app.cam.topDown
          ? V{0, 1, 0} : V{view.sy * view.cp, view.sp, view.cy * view.cp};
      bool visible[box_outer_edge_count()] = {};
      for (const auto &face : faceIndices) {
        V normal = cross(subtract(corners[face[1]], corners[face[0]]),
                         subtract(corners[face[2]], corners[face[0]]));
        V center = {(corners[face[0]][0] + corners[face[1]][0] + corners[face[2]][0] + corners[face[3]][0]) * 0.25f - pose.pos[0],
                    (corners[face[0]][1] + corners[face[1]][1] + corners[face[2]][1] + corners[face[3]][1]) * 0.25f - pose.pos[1],
                    (corners[face[0]][2] + corners[face[1]][2] + corners[face[2]][2] + corners[face[3]][2]) * 0.25f - pose.pos[2]};
        if (dot(normal, center) < 0.0f)
          for (float &component : normal) component = -component;
        if (dot(normal, towardCamera) <= 0.00001f) continue;
        for (int side = 0; side < 4; ++side) {
          int a = face[side], b = face[(side + 1) % 4];
          for (int edge = 0; edge < box_outer_edge_count(); ++edge) {
            const auto &pair = box_outer_edge_indices[edge];
            if ((pair[0] == a && pair[1] == b) ||
                (pair[0] == b && pair[1] == a)) visible[edge] = true;
          }
        }
      }
      for (int edge = 0; edge < box_outer_edge_count(); ++edge) {
        if (!visible[edge]) continue;
        const auto &pair = box_outer_edge_indices[edge];
        dl->AddLine(project(corners[pair[0]]), project(corners[pair[1]]),
                    IM_COL32(7, 12, 18, 34), 1.0f);
      }
    }
    if (const Node *selectedNode = app.doc.find(app.selected)) {
      Node selectedPose = app.preview_node(*selectedNode);
      const ImU32 outline = IM_COL32(255, 202, 112, 245);
      const V towardCamera = app.cam.topDown
          ? V{0, 1, 0} : V{view.sy * view.cp, view.sp, view.cy * view.cp};

      if (selectedPose.type == "Box" || selectedPose.type == "Mesh" ||
          selectedPose.type == "Marker") {
        const float halfSize = selectedPose.type == "Marker" ? 0.12f : 0.7f;
        V corners[8];
        for (int index = 0; index < 8; ++index) {
          V local = {index & 1 ? halfSize : -halfSize,
                     index & 2 ? halfSize : -halfSize,
                     index & 4 ? halfSize : -halfSize};
          corners[index] = transform(local, selectedPose);
        }
        const int faces[6][4] = {
            {0, 1, 3, 2}, {4, 6, 7, 5}, {0, 4, 5, 1},
            {2, 3, 7, 6}, {0, 2, 6, 4}, {1, 5, 7, 3}};
        bool visibleEdges[box_outer_edge_count()] = {};
        for (const auto &face : faces) {
          V normal = cross(subtract(corners[face[1]], corners[face[0]]),
                           subtract(corners[face[2]], corners[face[0]]));
          V faceCenter = {
              (corners[face[0]][0] + corners[face[1]][0] + corners[face[2]][0] + corners[face[3]][0]) * 0.25f - selectedPose.pos[0],
              (corners[face[0]][1] + corners[face[1]][1] + corners[face[2]][1] + corners[face[3]][1]) * 0.25f - selectedPose.pos[1],
              (corners[face[0]][2] + corners[face[1]][2] + corners[face[2]][2] + corners[face[3]][2]) * 0.25f - selectedPose.pos[2]};
          if (dot(normal, faceCenter) < 0.0f)
            for (float &component : normal) component = -component;
          if (dot(normal, towardCamera) <= 0.00001f) continue;
          for (int side = 0; side < 4; ++side) {
            int a = face[side], b = face[(side + 1) % 4];
            for (int edge = 0; edge < box_outer_edge_count(); ++edge) {
              const auto &pair = box_outer_edge_indices[edge];
              if ((pair[0] == a && pair[1] == b) ||
                  (pair[0] == b && pair[1] == a)) visibleEdges[edge] = true;
            }
          }
        }
        for (int edge = 0; edge < box_outer_edge_count(); ++edge) {
          if (!visibleEdges[edge]) continue;
          const auto &pair = box_outer_edge_indices[edge];
          dl->AddLine(project(corners[pair[0]]), project(corners[pair[1]]), outline, 2.0f);
        }
      } else {
        struct OutlineEdge { V a, b; int front = 0; int back = 0; };
        std::vector<OutlineEdge> edges;
        auto samePoint = [](V a, V b) {
          return std::fabs(a[0] - b[0]) < 0.0001f &&
                 std::fabs(a[1] - b[1]) < 0.0001f &&
                 std::fabs(a[2] - b[2]) < 0.0001f;
        };
        for (const Face &face : proxy(selectedPose)) {
          V points[] = {transform(face.a, selectedPose),
                        transform(face.b, selectedPose),
                        transform(face.c, selectedPose)};
          V normal = cross(subtract(points[1], points[0]),
                           subtract(points[2], points[0]));
          V faceCenter = {(points[0][0] + points[1][0] + points[2][0]) / 3.0f - selectedPose.pos[0],
                          (points[0][1] + points[1][1] + points[2][1]) / 3.0f - selectedPose.pos[1],
                          (points[0][2] + points[1][2] + points[2][2]) / 3.0f - selectedPose.pos[2]};
          if (dot(normal, faceCenter) < 0.0f)
            for (float &component : normal) component = -component;
          bool front = dot(normal, towardCamera) > 0.00001f;
          for (int side = 0; side < 3; ++side) {
            V a = points[side], b = points[(side + 1) % 3];
            auto found = std::find_if(edges.begin(), edges.end(), [&](const OutlineEdge &edge) {
              return (samePoint(edge.a, a) && samePoint(edge.b, b)) ||
                     (samePoint(edge.a, b) && samePoint(edge.b, a));
            });
            if (found == edges.end()) {
              edges.push_back({a, b, front ? 1 : 0, front ? 0 : 1});
            } else if (front) {
              ++found->front;
            } else {
              ++found->back;
            }
          }
        }
        for (const OutlineEdge &edge : edges) {
          if (edge.front > 0 && (edge.back > 0 || edge.front == 1))
            dl->AddLine(project(edge.a), project(edge.b), outline, 2.0f);
        }
      }
    }

  }
  if (landscape && (hovered || active)) {
    // Intersect the orthographic mouse ray with the sampled height surface.
    float y=0,wx=0,wz=0;
    int cx=0,cz=0;
    for (int i=0;i<4;++i) {
      float rx=(mouse.x-view.center.x)/view.scale, rz=((mouse.y-view.center.y)/view.scale+view.cp*(y-app.cam.target[1]))/view.sp;
      wx=rx*view.cy+rz*view.sy+app.cam.target[0]; wz=-rx*view.sy+rz*view.cy+app.cam.target[2];
      cx=(int)std::round(wx*2+31.5f); cz=(int)std::round(wz*2+31.5f);
      y=terrain_height(app,cx,cz);
    }
    if (cx>=0 && cx<64 && cz>=0 && cz<64) {
      if (ImGui::IsItemActivated() && ImGui::IsMouseDown(ImGuiMouseButton_Left)) { app.snapshot(); app.flattenTarget=app.doc.height[cz*64+cx]; }
      if (active && ImGui::IsMouseDown(ImGuiMouseButton_Left)) app.apply_brush(cx,cz);
      ImVec2 last{};
      for (int i=0;i<=64;++i) {
        float a=2*pi*i/64, x=wx+std::cos(a)*app.brushRadius*0.5f, z=wz+std::sin(a)*app.brushRadius*0.5f;
        float h=terrain_height(app,(int)std::round(x*2+31.5f),(int)std::round(z*2+31.5f));
        ImVec2 p=project({x,h+0.04f,z});
        if (i) dl->AddLine(last,p,IM_COL32(255,224,130,255),2);
        last=p;
      }
    }
  }
  if ((hovered || ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) &&
      !ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_F)) {
    if (const Node *n=app.doc.find(app.selected)) {
      Node framed=app.preview_node(*n);
      for (int i=0;i<3;++i) app.cam.target[i]=framed.pos[i];
      app.cam.dist=std::clamp(8.0f*std::max({1.0f,std::fabs(framed.scale[0]),
        std::fabs(framed.scale[1]),std::fabs(framed.scale[2])}),0.75f,500.0f);
    }
  }
  if (app.workspace == Workspace::Animation && !landscape)
    draw_spatial_animation_overlay(app, dl, project);

  if (!landscape && (app.workspace == Workspace::Scene ||
                     app.workspace == Workspace::Animation)) {
    struct Drag {
      bool active = false;
      int node = 0;
      int axis = -1;
      TransformMode mode = TransformMode::Translate;
      ImVec2 start{};
      ImVec2 direction{};
      V initial{};
      bool snapshotTaken = false;
    };
    static Drag drag;
    Node *selected = app.doc.find(app.selected);
    bool showGizmo = !app.playing && app.workspace == Workspace::Scene && app.transform != TransformMode::Select &&
                     selected && selected->id != 1;
    V origin{};
    if (showGizmo) origin = {selected->pos[0], selected->pos[1], selected->pos[2]};
    ImVec2 direction{};
    int axis = -1;
    if (showGizmo)
      axis = draw_gizmo(dl, project, origin, app.transform, mouse,
                        drag.active ? drag.axis : -1, view.scale, direction);

    if (!app.playing && !drag.active && hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
        !io.KeyAlt && !io.KeyShift) {
      if (axis >= 0 && showGizmo) {
        const float *values = app.transform == TransformMode::Translate ? selected->pos :
          app.transform == TransformMode::Rotate ? selected->rot : selected->scale;
        std::copy(values, values + 3, drag.initial.begin());
        drag = {true, selected->id, axis, app.transform, mouse, direction, drag.initial, false};
        viewportGizmoDragActive = true;
      } else {
        float bestDepth = -1e30f;
        int picked = 0;
        for (const Node &object : app.doc.nodes) {
          if (!object.visible || !show_helper(app, object)) continue;
          for (const Face &face : proxy(object)) {
            float depthA, depthB, depthC;
            ImVec2 a = project(transform(face.a, object), &depthA);
            ImVec2 b = project(transform(face.b, object), &depthB);
            ImVec2 c = project(transform(face.c, object), &depthC);
            auto side = [&](ImVec2 from, ImVec2 to) {
              return (mouse.x - from.x) * (to.y - from.y) -
                     (mouse.y - from.y) * (to.x - from.x);
            };
            float sideA = side(a, b);
            float sideB = side(b, c);
            float sideC = side(c, a);
            float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
            if (std::fabs(area) < 0.001f) continue;
            bool inside = (sideA >= 0 && sideB >= 0 && sideC >= 0) ||
                          (sideA <= 0 && sideB <= 0 && sideC <= 0);
            if (!inside) continue;
            float depth = (depthA + depthB + depthC) / 3.0f;
            if (depth > bestDepth) {
              bestDepth = depth;
              picked = object.id;
            }
          }
        }
        DoubleClickTarget target = double_click_target(
            ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left), picked != 0,
            io.KeyAlt, io.KeyShift);
        if (picked != 0) app.selected = picked;
        if (target == DoubleClickTarget::Inspector) {
          app.contextAnchor = mouse;
          app.contextInspectorOpen = true;
          app.quickContextOpen = false;
          app.contextOpenedFrame = ImGui::GetFrameCount();
          if (!app.contextInspectorPinned) app.contextPositionInitialized = false;
        } else if (target == DoubleClickTarget::QuickContext) {
          app.contextAnchor = mouse;
          app.quickContextOpen = true;
          app.contextInspectorOpen = false;
          app.contextOpenedFrame = ImGui::GetFrameCount();
        }
      }
    }

    if (!app.playing && app.workspace == Workspace::Scene && drag.active &&
        ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
      Node *object = app.doc.find(drag.node);
      if (object) {
        float deltaX = mouse.x - drag.start.x;
        float deltaY = mouse.y - drag.start.y;
        float denominator = std::max(0.0001f,
            drag.direction.x * drag.direction.x + drag.direction.y * drag.direction.y);
        float amount = (deltaX * drag.direction.x + deltaY * drag.direction.y) / denominator;
        if (std::fabs(amount) > 0.0001f && !drag.snapshotTaken) {
          app.snapshot();
          drag.snapshotTaken = true;
        }
        if (drag.mode == TransformMode::Rotate) amount *= 0.8f;
        if (drag.mode == TransformMode::Scale) amount *= 0.5f;
        std::array<float, 3> value = apply_gizmo_axis_drag(drag.initial, drag.axis,
            amount, drag.mode, app.gridSnap, app.gridStep);
        float *target = drag.mode == TransformMode::Translate ? object->pos :
          drag.mode == TransformMode::Rotate ? object->rot : object->scale;
        std::copy(value.begin(), value.end(), target);
      }
    } else {
      drag.active = false;
      viewportGizmoDragActive = false;
    }
  }
  dl->PopClipRect();

  if (!app.playing) {
    // Camera-aligned orientation cube: the projected world axes rotate with the view.
    ImVec2 cubeCenter(pos.x + size.x - 43.0f, pos.y + 43.0f);
    const float cubeScale = 19.0f;
    ImVec2 projectedOrigin = project({0, 0, 0});
    V axes[3] = {{1,0,0}, {0,1,0}, {0,0,1}};
    const ImU32 axisColors[] = {IM_COL32(224, 91, 98, 255),
                                IM_COL32(105, 205, 127, 255),
                                IM_COL32(100, 151, 232, 255)};
    ImVec2 projected[3];
    for (int axis = 0; axis < 3; ++axis) {
      float depth = 0.0f;
      ImVec2 point = project(axes[axis], &depth);
      (void)depth;
      float dx = point.x - projectedOrigin.x;
      float dy = point.y - projectedOrigin.y;
      float length = std::max(0.001f, std::hypot(dx, dy));
      projected[axis] = ImVec2(cubeCenter.x + dx / length * cubeScale,
                               cubeCenter.y + dy / length * cubeScale);
    }
    dl->AddCircleFilled(cubeCenter, 26.0f, IM_COL32(15, 20, 27, 218), 32);
    dl->AddCircle(cubeCenter, 26.0f, IM_COL32(143, 166, 190, 145), 32, 1.0f);
    for (int axis = 0; axis < 3; ++axis) {
      ImVec2 end(projected[axis].x, projected[axis].y);
      dl->AddLine(cubeCenter, end, axisColors[axis], 2.6f);
      dl->AddCircleFilled(end, 4.5f, axisColors[axis], 16);
      const char labels[] = {'X', 'Y', 'Z'};
      dl->AddText(ImVec2(end.x + 4.0f, end.y - 6.0f), axisColors[axis],
                  &labels[axis], &labels[axis] + 1);
    }
  }
}

void draw_viewport_context_inspector(EditorApp &app)
{
  if (app.playing || !app.contextInspectorOpen || app.workspace == Workspace::Landscape) return;

  ImVec2 desired = app.contextInspectorPinned && app.contextPositionInitialized
      ? app.contextPosition : ImVec2(app.contextAnchor.x + 14.0f, app.contextAnchor.y + 14.0f);
  ImVec2 position = clamp_popup_position(desired, app.contextSize,
                                         app.viewportMin, app.viewportMax);
  if (!app.contextInspectorPinned)
    ImGui::SetNextWindowPos(position, ImGuiCond_Always);
  else if (!app.contextPositionInitialized)
    ImGui::SetNextWindowPos(position, ImGuiCond_FirstUseEver);
  float maxWidth = std::max(220.0f, app.viewportMax.x - app.viewportMin.x - 12.0f);
  float maxHeight = std::max(180.0f, app.viewportMax.y - app.viewportMin.y - 12.0f);
  ImGui::SetNextWindowSizeConstraints({std::min(280.0f, maxWidth), 160.0f},
                                      {std::min(420.0f, maxWidth), maxHeight});

  ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse;
  if (!app.contextInspectorPinned) flags |= ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
      ImGuiWindowFlags_NoResize;
  bool open = true;
  if (ImGui::Begin("Context Inspector", &open, flags)) {
    app.contextPopupHovered = app.contextPopupHovered || ImGui::IsWindowHovered();
    bool pinned = app.contextInspectorPinned;
    if (ImGui::Checkbox("Pin", &pinned)) {
      app.contextInspectorPinned = pinned;
      app.contextPositionInitialized = pinned;
    }
    ImGui::SameLine();
    ImGui::TextDisabled(app.contextInspectorPinned ? "Pinned · drag to move" : "Esc or click outside to close");
    ImGui::Separator();
    draw_contextual_inspector(app);
  }
  if (!open) {
    app.contextInspectorOpen = false;
    app.contextInspectorPinned = false;
  }
  app.contextPosition = ImGui::GetWindowPos();
  app.contextSize = ImGui::GetWindowSize();
  app.contextPositionInitialized = true;
  ImGui::End();
}

void draw_quick_context(EditorApp &app)
{
  if (app.playing || !app.quickContextOpen || app.workspace == Workspace::Landscape) return;
  ImVec2 desired(app.contextAnchor.x + 12.0f, app.contextAnchor.y + 12.0f);
  ImVec2 position = clamp_popup_position(desired, {220.0f, 250.0f},
                                         app.viewportMin, app.viewportMax);
  ImGui::SetNextWindowPos(position, ImGuiCond_Always);
  ImGui::SetNextWindowSize({220.0f, 0.0f}, ImGuiCond_Always);
  bool open = true;
  if (ImGui::Begin("Quick Context", &open, ImGuiWindowFlags_AlwaysAutoResize |
                    ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove)) {
    app.contextPopupHovered = app.contextPopupHovered || ImGui::IsWindowHovered();
    ImGui::TextDisabled("Quick actions");
    ImGui::Separator();
    auto addNode = [&](const char *name, const char *type) {
      app.snapshot();
      app.selected = app.doc.add_node(name, type);
      app.contextInspectorOpen = true;
      app.quickContextOpen = false;
      app.contextAnchor = ImGui::GetMousePos();
      app.contextOpenedFrame = ImGui::GetFrameCount();
      if (!app.contextInspectorPinned) app.contextPositionInitialized = false;
    };
    if (ImGui::MenuItem("Add Box")) addNode("Box", "Box");
    if (ImGui::MenuItem("Add Light")) addNode("Light", "Light");
    if (ImGui::MenuItem("Add Camera")) addNode("Camera", "Camera");
    if (ImGui::MenuItem("Add Empty Node")) addNode("Empty", "Node");
    ImGui::Separator();
    if (ImGui::MenuItem("Frame Selected", "F", false, app.selected > 1)) {
      if (const Node *node = app.doc.find(app.selected)) {
        Node pose = app.preview_node(*node);
        for (int axis = 0; axis < 3; ++axis) app.cam.target[axis] = pose.pos[axis];
        app.cam.dist = std::clamp(8.0f * std::max({1.0f, std::fabs(pose.scale[0]),
            std::fabs(pose.scale[1]), std::fabs(pose.scale[2])}), 0.75f, 500.0f);
      }
      app.quickContextOpen = false;
    }
    if (ImGui::MenuItem("Reset Camera")) {
      app.cam = EditorCamera{};
      app.quickContextOpen = false;
    }
  }
  if (!open) app.quickContextOpen = false;
  ImGui::End();
}

void draw_viewport_toolbar(EditorApp &app)
{
  if (app.playing) return;
  const char *labels[] = {"Select", "Move", "Rotate", "Scale"};
  const char *tooltips[] = {"Select objects", "Move selected objects", "Rotate selected objects",
                            "Scale selected objects"};
  TransformMode modes[] = {TransformMode::Select, TransformMode::Translate,
                           TransformMode::Rotate, TransformMode::Scale};
  ImGui::SetNextWindowPos({app.viewportMin.x + 12.0f, app.viewportMin.y + 10.0f}, ImGuiCond_Always);
  ImGui::SetNextWindowBgAlpha(0.78f);
  ImGui::Begin("Viewport Tools", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
      ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 5.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7.0f, 3.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 2.0f));
  for (int index = 0; index < 4; ++index) {
    bool active = app.transform == modes[index];
    if (active) {
      ImGui::PushStyleColor(ImGuiCol_Button, StudioTheme::tokens().accentSoft);
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.245f, 0.420f, 0.505f, 1.0f));
      ImGui::PushStyleColor(ImGuiCol_ButtonActive, StudioTheme::tokens().accent);
    }
    if (ImGui::SmallButton(labels[index])) app.transform = modes[index];
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tooltips[index]);
    if (active) ImGui::PopStyleColor(3);
    if (index != 3) ImGui::SameLine();
  }
  ImGui::SameLine();
  ImGui::Checkbox("Snap", &app.gridSnap);
  ImGui::SameLine();
  ImGui::Checkbox("Grid", &app.showGrid);
  ImGui::SameLine();
  const char *viewNames[] = {"Perspective", "Isometric", "Top", "Front", "Side"};
  int viewIndex = (int)app.cam.preset;
  ImGui::SetNextItemWidth(122.0f);
  if (ImGui::BeginCombo("##camera_view", viewNames[viewIndex])) {
    for (int index = 0; index < IM_ARRAYSIZE(viewNames); ++index) {
      if (ImGui::Selectable(viewNames[index], viewIndex == index))
        app.set_camera_preset((CameraPreset)index);
    }
    ImGui::EndCombo();
  }
  ImGui::SameLine(0.0f, 8.0f);
  ImGui::TextDisabled("Fly");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(76.0f);
  ImGui::PushFont(StudioTheme::mono_font(), 0.0f);
  ImGui::DragFloat("##fly_speed", &app.cam.flySpeed, 0.25f, 0.5f, 80.0f, "%.1f");
  ImGui::PopFont();
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("Fly speed");
  app.cam.flySpeed = std::clamp(app.cam.flySpeed, 0.5f, 80.0f);
  ImGui::SameLine();
  ImGui::TextDisabled("Shading");
  ImGui::SameLine();
  const char *shadingNames[] = {"Lit", "Unlit", "Wireframe", "MatCap"};
  int shadingIndex = (int)app.shading;
  ImGui::SetNextItemWidth(92.0f);
  if (ImGui::BeginCombo("##shading_mode", shadingNames[shadingIndex])) {
    for (int index = 0; index < IM_ARRAYSIZE(shadingNames); ++index) {
      if (ImGui::Selectable(shadingNames[index], shadingIndex == index)) {
        app.shading = (ShadingMode)index;
        app.doc.shadingMode = index;
        app.sceneDirty = true;
      }
    }
    ImGui::EndCombo();
  }
  if (app.shading == ShadingMode::MatCap) {
    ImGui::SameLine();
    const char *presetNames[] = {"Studio Clay", "Cool Slate", "Warm Terracotta", "Aged Brass"};
    int preset = (int)app.matcapPreset;
    ImGui::SetNextItemWidth(138.0f);
    if (ImGui::BeginCombo("##matcap_preset", presetNames[preset])) {
      for (int index = 0; index < IM_ARRAYSIZE(presetNames); ++index)
        if (ImGui::Selectable(presetNames[index], preset == index)) {
          app.matcapPreset = (MatCapPreset)index;
          app.doc.matcapPreset = index;
          app.sceneDirty = true;
        }
      ImGui::EndCombo();
    }
  }
  ImGui::PopStyleVar(3);
  ImGui::End();
}

void draw_viewport_panel(EditorApp &app)
{
  ImGui::PushStyleColor(ImGuiCol_WindowBg, StudioTheme::tokens().panelBg);
  ImGui::Begin("Viewport", nullptr, main_panel_window_flags(app.layoutUnlocked));
  draw_viewport_canvas(app, false);
  draw_viewport_toolbar(app);
  draw_viewport_context_inspector(app);
  draw_quick_context(app);
  ImGui::End();
  ImGui::PopStyleColor();
}
