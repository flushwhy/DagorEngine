#include "editor_app.h"
#include "material_palette.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {
using V = std::array<float, 3>;
constexpr float pi = 3.14159265358979323846f;
struct View {
  ImVec2 center;
  float scale, cy, sy, cp, sp;
  ImVec2 project(V v, float *depth = nullptr) const {
    float rx = v[0] * cy - v[2] * sy, rz = v[0] * sy + v[2] * cy;
    if (depth) *depth = cp * rz + sp * v[1];
    return {center.x + rx * scale, center.y + (sp * rz - cp * v[1]) * scale};
  }
};
struct Face { V a, b, c; ImU32 color; };
struct DrawFace { ImVec2 a, b, c; float depth; ImU32 color; bool ground; };
V subtract(V a, V b) { return {a[0]-b[0],a[1]-b[1],a[2]-b[2]}; }
float dot(V a, V b) { return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]; }
V cross(V a, V b) { return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]}; }
V normalized(V a) {
  float length=std::sqrt(dot(a,a));
  return length>0.00001f ? V{a[0]/length,a[1]/length,a[2]/length} : V{0,1,0};
}
ImU32 lit_color(ImU32 base, V normal, float occlusion, const EditorApp &app, V position, const std::vector<Node> &lights)
{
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
void backdrop(ImDrawList *dl, ImVec2 p, ImVec2 size, const Environment &env)
{
  float horizon = p.y + size.y * 0.46f;
  auto color = [](const V &v) {
    return IM_COL32((int)(std::clamp(v[0],0.0f,1.0f)*255),
                    (int)(std::clamp(v[1],0.0f,1.0f)*255),
                    (int)(std::clamp(v[2],0.0f,1.0f)*255), 255);
  };
  ImU32 zenith = color(env.skyTop);
  ImU32 sky = color(env.skyHorizon);
  ImU32 haze = color(env.fogEnabled ? env.fogColor : env.skyHorizon);
  ImU32 ground = color(env.groundColor);
  V bottomColor = {env.groundColor[0]*0.65f, env.groundColor[1]*0.65f, env.groundColor[2]*0.65f};
  ImU32 bottom = color(bottomColor);
  auto band = [&](float y0, float y1, ImU32 a, ImU32 b) {
    dl->AddRectFilledMultiColor({p.x,y0},{p.x+size.x,y1},a,a,b,b);
  };
  band(p.y, horizon-12, zenith, sky);
  band(horizon-12, horizon+12, sky, haze);
  band(horizon+12, p.y+size.y*0.75f, haze, ground);
  band(p.y+size.y*0.75f, p.y+size.y, ground, bottom);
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
    faces.push_back({p[q[0]],p[q[1]],p[q[2]],color});
    faces.push_back({p[q[0]],p[q[2]],p[q[3]],color});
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
  } else if (n.type == "Camera") {
    add_box(f, {-0.65f,-0.45f,-0.5f}, {0.65f,0.45f,0.5f}, col);
    V p[] = {{-0.7f,-0.5f,1},{0.7f,-0.5f,1},{0.7f,0.5f,1},{-0.7f,0.5f,1}};
    for (int i = 0; i < 4; ++i) f.push_back({{0,0,0.4f},p[i],p[(i+1)%4],col});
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
  return n.type=="Plane" || n.material=="floor" || n.material=="stone_tile" ||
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
  out.push_back({pa,pb,pc,(da+db+dc)/3,col,ground});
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
void ghost_node(ImDrawList *dl, Project project, const Node &n, ImU32 color)
{
  for (const Face &f:proxy(n)) {
    ImVec2 a=project(transform(f.a,n)), b=project(transform(f.b,n)), c=project(transform(f.c,n));
    dl->AddLine(a,b,color,0.8f); dl->AddLine(b,c,color,0.8f); dl->AddLine(c,a,color,0.8f);
  }
}

}

void draw_viewport_canvas(EditorApp &app, bool landscape)
{
  ImVec2 pos=ImGui::GetCursorScreenPos(), size=ImGui::GetContentRegionAvail();
  if (size.x < 20 || size.y < 20) return;
  ImGui::InvisibleButton("viewport_canvas",size,ImGuiButtonFlags_MouseButtonLeft|ImGuiButtonFlags_MouseButtonRight|ImGuiButtonFlags_MouseButtonMiddle);
  bool hovered=ImGui::IsItemHovered(), active=ImGui::IsItemActive();
  ImVec2 mouse=ImGui::GetMousePos();
  if (!app.cam.topDown && hovered && ImGui::IsMouseDragging(ImGuiMouseButton_Right)) {
    ImVec2 d=ImGui::GetMouseDragDelta(ImGuiMouseButton_Right);
    app.cam.yaw-=d.x*0.008f; app.cam.pitch=std::clamp(app.cam.pitch+d.y*0.006f,0.08f,1.45f);
    ImGui::ResetMouseDragDelta(ImGuiMouseButton_Right);
  }
  if (hovered && ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
    ImVec2 d=ImGui::GetMouseDragDelta(ImGuiMouseButton_Middle);
    float s=size.x/(app.cam.dist*1.5f), cy=std::cos(app.cam.yaw), sy=std::sin(app.cam.yaw);
    if (app.cam.topDown) { cy=1; sy=0; s=std::min(size.x/(app.cam.dist*1.5f),size.y/app.cam.dist); }
    app.cam.target[0]-=(d.x*cy+d.y*sy)/s; app.cam.target[2]-=(-d.x*sy+d.y*cy)/s;
    ImGui::ResetMouseDragDelta(ImGuiMouseButton_Middle);
  }
  if (hovered) app.cam.dist=std::clamp(app.cam.dist*std::exp(-ImGui::GetIO().MouseWheel*0.12f),4.0f,120.0f);
  float viewScale=app.cam.topDown
    ? std::min(size.x/(app.cam.dist*1.5f),size.y/app.cam.dist)
    : std::clamp(size.x/(app.cam.dist*1.5f),4.0f,90.0f);
  View view{{pos.x+size.x/2,pos.y+size.y/2},viewScale,
            app.cam.topDown?1.0f:std::cos(app.cam.yaw),app.cam.topDown?0.0f:std::sin(app.cam.yaw),
            app.cam.topDown?0.0f:std::cos(app.cam.pitch),app.cam.topDown?1.0f:std::sin(app.cam.pitch)};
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
    float gridX=std::floor(app.cam.target[0]/2)*2, gridZ=std::floor(app.cam.target[2]/2)*2;
    for (int i=-30;i<=30;++i) for (int j=-30;j<30;j+=2) {
      auto gridLine=[&](V a,V b) {
        float dx=(a[0]+b[0])*0.5f-app.cam.target[0], dz=(a[2]+b[2])*0.5f-app.cam.target[2];
        float fade=std::clamp(1.0f-std::hypot(dx,dz)/22.0f,0.0f,1.0f);
        if (app.cam.topDown) {
          bool major=(int)std::round(a[0])%5==0 && a[0]==b[0] ||
                     (int)std::round(a[2])%5==0 && a[2]==b[2];
          dl->AddLine(project(a),project(b),IM_COL32(125,140,148,major?85:42),1);
        } else if (fade>0) dl->AddLine(project(a),project(b),IM_COL32(150,163,165,(int)(100*fade*fade)));
      };
      gridLine({gridX+i,0,gridZ+j},{gridX+i,0,gridZ+j+2});
      gridLine({gridX+j,0,gridZ+i},{gridX+j+2,0,gridZ+i});
    }
    for (const Node &base:app.doc.nodes) {
      if (!base.visible || !show_helper(app,base)) continue;
      Node n=app.preview_node(base);
      for (const Face &f:proxy(n)) {
        V a=transform(f.a,n),b=transform(f.b,n),c=transform(f.c,n);
        for (int i=0;i<3;++i) { a[i]-=app.cam.target[i]; b[i]-=app.cam.target[i]; c[i]-=app.cam.target[i]; }
        V normal=cross(subtract(b,a),subtract(c,a));
        V center={(a[0]+b[0]+c[0])/3-(n.pos[0]-app.cam.target[0]),
                  (a[1]+b[1]+c[1])/3-(n.pos[1]-app.cam.target[1]),
                  (a[2]+b[2]+c[2])/3-(n.pos[2]-app.cam.target[2])};
        if (dot(normal,center)<0 || (n.type=="Plane" && normal[1]<0))
          for (float &v:normal) v=-v;
        // Closed proxies are opaque. Rear faces can otherwise sort in front of
        // a neighboring wall at a corner and produce a long diagonal sliver.
        V towardCamera=app.cam.topDown ? V{0,1,0} : V{view.sy*view.cp,view.sp,view.cy*view.cp};
        if (n.type!="Plane" && dot(normal,towardCamera)<=0.000001f) continue;
        float groundAO=0.82f+0.18f*std::clamp((center[1]+n.pos[1]+0.7f)/1.4f,0.0f,1.0f);
        V worldCenter = {center[0] + n.pos[0], center[1] + n.pos[1], center[2] + n.pos[2]};
        ImU32 col=lit_color(f.color,normal,groundAO,app,worldCenter,lights);
        queue_face(faces,view,a,b,c,col,ground_material(n));
      }
    }
  }
  std::sort(faces.begin(),faces.end(),[](const DrawFace &a,const DrawFace &b){
    if (a.ground!=b.ground) return a.ground;
    return a.depth<b.depth;
  });
  ImDrawListFlags savedFlags = dl->Flags;
  dl->Flags &= ~ImDrawListFlags_AntiAliasedFill;
  auto drawFace=[&](const DrawFace &f) {
    dl->AddTriangleFilled(f.a,f.b,f.c,f.color);
    if (landscape && app.terrainWire) dl->AddTriangle(f.a,f.b,f.c,IM_COL32(155,199,190,115),0.8f);
  };
  size_t firstObject=0;
  while (firstObject<faces.size() && faces[firstObject].ground) drawFace(faces[firstObject++]);
  if (app.cam.topDown && !landscape) {
    float gx=std::floor(app.cam.target[0]), gz=std::floor(app.cam.target[2]);
    for (int i=-30;i<=30;++i) {
      ImU32 col=IM_COL32(150,165,172,(i%5==0)?58:27);
      dl->AddLine(project({gx+i,0,gz-30}),project({gx+i,0,gz+30}),col,1);
      dl->AddLine(project({gx-30,0,gz+i}),project({gx+30,0,gz+i}),col,1);
    }
  }
  if (!landscape) {
    // A single feathered footprint per eligible object, drawn over the floor.
    ImVec2 uv=ImGui::GetFontTexUvWhitePixel();
    for (const Node &base:app.doc.nodes) {
      if (!base.visible || !casts_shadow(base) || proxy(base).empty()) continue;
      Node n=app.preview_node(base);
      float h=std::max(0.0f,n.pos[1]);
      float rx=std::min(2.0f,std::max(0.2f,std::fabs(n.scale[0])*0.75f));
      float rz=std::min(2.0f,std::max(0.2f,std::fabs(n.scale[2])*0.75f));
      ImVec2 center=project({n.pos[0]+h*0.20f,0.012f,n.pos[2]-h*0.15f});
      for (int k=0;k<24;++k) {
        auto edge=[&](float a) {
          float x=std::cos(a)*rx*1.25f,z=std::sin(a)*rz*1.25f;
          float r=n.rot[1]*pi/180, c=std::cos(r),s=std::sin(r);
          return project({n.pos[0]+h*0.20f+x*c+z*s,0.012f,n.pos[2]-h*0.15f-x*s+z*c});
        };
        dl->PrimReserve(3,3);
        dl->PrimVtx(center,uv,IM_COL32(8,13,17,42));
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
  for (size_t i=firstObject;i<faces.size();++i) drawFace(faces[i]);
  dl->Flags = savedFlags;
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
  if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) &&
      !ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_F)) {
    if (const Node *n=app.doc.find(app.selected)) {
      Node framed=app.preview_node(*n);
      for (int i=0;i<3;++i) app.cam.target[i]=framed.pos[i];
      app.cam.dist=std::clamp(8.0f*std::max({1.0f,std::fabs(framed.scale[0]),
        std::fabs(framed.scale[1]),std::fabs(framed.scale[2])}),4.0f,120.0f);
    }
  }
  if (app.workspace == Workspace::Animation && !landscape) {
    const Node *n=app.doc.find(app.selected);
    if (n && !n->keys[0].empty()) {
      const auto &keys=n->keys[0];
      auto path_point=[&](float time) {
        Node at=app.preview_node_at(*n,time);
        return project({at.pos[0],at.pos[1],at.pos[2]});
      };
      ImVec2 prev=path_point(keys.front().time);
      for (size_t i=1;i<keys.size();++i) {
        ImVec2 p=path_point(keys[i].time);
        dl->AddLine(prev,p,IM_COL32(245,191,93,255),2.5f); prev=p;
      }
      int first=(int)std::ceil(keys.front().time*app.doc.fps);
      int last=(int)std::floor(keys.back().time*app.doc.fps);
      for (int frame=first;frame<=last && frame-first<7200;++frame)
        dl->AddCircleFilled(path_point((float)frame/app.doc.fps),2,IM_COL32(255,219,143,220),8);
      if (app.onionSkin) {
        int current=app.timelineNode==n->id && app.timelineTrack==0 ? app.timelineKey : -1;
        if (current>=0 && current<(int)keys.size()) {
          if (current>0) ghost_node(dl,project,app.preview_node_at(*n,keys[current-1].time),IM_COL32(105,190,245,75));
          if (current+1<(int)keys.size()) ghost_node(dl,project,app.preview_node_at(*n,keys[current+1].time),IM_COL32(105,190,245,75));
        }
      }
      for (const auto &event:app.doc.events) {
        ImVec2 p=path_point(event.time);
        dl->AddCircleFilled(p,5,IM_COL32(205,125,245,255));
        dl->AddText({p.x+7,p.y-17},IM_COL32(230,185,255,255),event.name.c_str());
      }
      for (int i=0;i<(int)keys.size();++i) {
        const auto &v=keys[i].value;
        ImVec2 p=project(v);
        if (app.smokeTest && i==1 && app.smokeKeyScreen.x==0) app.smokeKeyScreen=p;
        bool selected=app.timelineNode==n->id && app.timelineTrack==0 && app.timelineKey==i;
        bool hover=std::hypot(mouse.x-p.x,mouse.y-p.y)<10;
        dl->AddCircleFilled(p,selected?7:6,selected?IM_COL32(255,235,140,255):
          hover?IM_COL32(255,255,210,255):IM_COL32(245,175,70,255));
        dl->AddCircle(p,selected?9:8,IM_COL32(45,35,25,255),16,1.5f);
      }
    }
  }
  if (!landscape && (app.workspace == Workspace::Scene || app.workspace == Workspace::Animation)) {
    struct Drag {
      bool active=false, key=false;
      int node=0, index=-1, axis=-1;
      TransformMode mode=TransformMode::Translate;
      ImVec2 start{}, dir{};
      V initial{};
    };
    static Drag drag;
    bool animation=app.workspace==Workspace::Animation;
    Node *node=app.doc.find(app.selected);
    int key=animation && app.timelineNode==app.selected && app.timelineTrack==0 ? app.timelineKey : -1;
    bool validKey=node && key>=0 && key<(int)node->keys[0].size();
    V origin{};
    bool showGizmo=node && (animation?validKey:node->id!=1);
    if (showGizmo) origin=animation?node->keys[0][key].value:V{node->pos[0],node->pos[1],node->pos[2]};
    ImVec2 dir{};
    int axis=-1;
    TransformMode mode=animation?TransformMode::Translate:app.transform;
    if (showGizmo) axis=draw_gizmo(dl,project,origin,mode,mouse,drag.active?drag.axis:-1,view.scale,dir);
    int point=-1;
    if (animation && node) {
      float nearest=10;
      for (int i=0;i<(int)node->keys[0].size();++i) {
        ImVec2 p=project(node->keys[0][i].value);
        float d=std::hypot(mouse.x-p.x,mouse.y-p.y);
        if (d<nearest) { nearest=d; point=i; }
      }
    }
    if (!drag.active && hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      if (axis>=0 && showGizmo && point<0) {
        app.snapshot(); drag={true,animation,app.selected,key,axis,mode,mouse,dir,origin};
        if (!animation && node) {
          const float *v=mode==TransformMode::Translate?node->pos:mode==TransformMode::Rotate?node->rot:node->scale;
          std::copy(v,v+3,drag.initial.begin());
        }
      } else if (animation && point>=0 && node) {
        app.select_key(0,point); app.snapshot();
        drag={true,true,node->id,point,-1,TransformMode::Translate,mouse,{},node->keys[0][point].value};
      } else if (!animation && axis<0) {
        float bestDepth=-1e30f; int picked=0;
        for (const Node &obj:app.doc.nodes) {
          if (!obj.visible || !show_helper(app,obj)) continue;
          for (const Face &f:proxy(obj)) {
            float da,db,dc;
            ImVec2 a=project(transform(f.a,obj),&da), b=project(transform(f.b,obj),&db), c=project(transform(f.c,obj),&dc);
            auto side=[&](ImVec2 u,ImVec2 v) { return (mouse.x-u.x)*(v.y-u.y)-(mouse.y-u.y)*(v.x-u.x); };
            float s1=side(a,b),s2=side(b,c),s3=side(c,a);
            float area=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
            if (std::fabs(area)<0.001f) continue;
            if ((s1>=0 && s2>=0 && s3>=0) || (s1<=0 && s2<=0 && s3<=0)) {
              float depth=(da+db+dc)/3;
              if (depth>bestDepth) { bestDepth=depth; picked=obj.id; }
            }
          }
        }
        if (picked) app.selected=picked;
      }
    }
    if (drag.active && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
      Node *d=app.doc.find(drag.node);
      if (d) {
        float dx=mouse.x-drag.start.x,dy=mouse.y-drag.start.y;
        V value=drag.initial;
        if (drag.axis<0) {
          float rx=dx/view.scale, rz=dy/(view.scale*view.sp);
          value[0]+=rx*view.cy+rz*view.sy; value[2]+=-rx*view.sy+rz*view.cy;
          if (app.cam.topDown && app.gridSnap) for (int i:{0,2})
            value[i]=std::round(value[i]/app.gridStep)*app.gridStep;
        } else {
          float denom=std::max(0.0001f,drag.dir.x*drag.dir.x+drag.dir.y*drag.dir.y);
          float delta=(dx*drag.dir.x+dy*drag.dir.y)/denom;
          if (drag.mode==TransformMode::Rotate) delta=(dx*drag.dir.x+dy*drag.dir.y)*0.8f;
          if (drag.mode==TransformMode::Scale) delta*=0.5f;
          value[drag.axis]+=delta;
          if (app.cam.topDown && app.gridSnap && drag.mode==TransformMode::Translate)
            value[drag.axis]=std::round(value[drag.axis]/app.gridStep)*app.gridStep;
          if (drag.mode==TransformMode::Scale) value[drag.axis]=std::max(0.01f,value[drag.axis]);
        }
        if (drag.key && drag.node==app.selected) app.set_position_key(drag.index,value);
        else if (!drag.key) {
          float *v=drag.mode==TransformMode::Translate?d->pos:drag.mode==TransformMode::Rotate?d->rot:d->scale;
          std::copy(value.begin(),value.end(),v);
        }
      }
    } else drag.active=false;
  }
  dl->PopClipRect();
}

void draw_viewport_panel(EditorApp &app)
{
  ImGui::Begin("Viewport",nullptr,ImGuiWindowFlags_NoCollapse);
  const char *labels[]={"T","R","S"};
  TransformMode modes[]={TransformMode::Translate,TransformMode::Rotate,TransformMode::Scale};
  for (int i=0;i<3;++i) {
    bool selected=app.transform==modes[i];
    if (selected) ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(0.26f,0.44f,0.56f,1));
    if (ImGui::Button(labels[i])) app.transform=modes[i];
    if (selected) ImGui::PopStyleColor();
    ImGui::SameLine();
  }
  if (ImGui::Button(app.cam.topDown?"Top-Down 2D [V]":"Isometric [V]")) app.cam.topDown=!app.cam.topDown;
  ImGui::SameLine();
  ImGui::Checkbox("Grid snap",&app.gridSnap);
  ImGui::SameLine();
  ImGui::TextDisabled("RMB orbit   MMB pan   wheel zoom   F frame");
  ImGui::Separator();
  draw_viewport_canvas(app,false);
  ImGui::End();
}
