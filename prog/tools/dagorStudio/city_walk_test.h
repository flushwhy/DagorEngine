#pragma once

#include "scene_doc.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

namespace CityWalk {
using Rgb = std::array<float, 3>;
inline Rgb procedural_sky(float x, float y, float z)
{
  const float length = std::sqrt(x*x + y*y + z*z);
  if (length < 0.00001f) return {0.12f, 0.16f, 0.23f};
  y = std::clamp(y / length, -1.0f, 1.0f);
  const float horizon = std::exp(-std::fabs(y) * 5.2f);
  const float zenith = std::clamp(y, 0.0f, 1.0f);
  const float nadir = std::clamp(-y, 0.0f, 1.0f);
  const float warmBand = horizon * std::exp(-std::pow((y + 0.015f) * 17.0f, 2.0f));
  const float azimuth = std::atan2(z, x);
  const float sunAngle = std::remainder(azimuth - 0.72f, 6.2831853f);
  const float sun = std::exp(-(sunAngle*sunAngle*5.0f + std::pow((y - 0.075f)*12.0f, 2.0f)));
  Rgb c{};
  const Rgb top{0.055f, 0.095f, 0.19f}, mid{0.30f, 0.39f, 0.49f}, ground{0.045f, 0.055f, 0.075f};
  for (int i=0;i<3;++i) c[i] = (mid[i] * horizon + top[i] * (1.0f-horizon) * (1.0f-nadir) + ground[i]*nadir);
  c[0] += warmBand*0.19f + sun*0.62f;
  c[1] += warmBand*0.075f + sun*0.31f;
  c[2] += warmBand*0.025f + sun*0.12f;
  for (float &v : c) v = std::clamp(v, 0.0f, 1.0f);
  return c;
}

// Radiance RGBE reader. Rejects malformed headers, dimensions and scanlines.
inline bool load_radiance_hdr(const std::string &path, std::vector<Rgb> &pixels,
                              int &width, int &height, std::string *error = nullptr)
{
  auto fail = [&](const char *message) { if (error) *error = message; pixels.clear(); width = height = 0; return false; };
  std::ifstream in(path, std::ios::binary);
  if (!in) return fail("cannot open HDR environment file");
  std::string line;
  if (!std::getline(in, line) || line.rfind("#?", 0) != 0) return fail("invalid Radiance HDR signature");
  bool format = false;
  while (std::getline(in, line) && !line.empty() && line != "\r")
    if (line.find("FORMAT=32-bit_rle_rgbe") != std::string::npos) format = true;
  if (!format) return fail("unsupported or missing Radiance RGBE format");
  if (!std::getline(in, line)) return fail("missing HDR resolution");
  int w=0,h=0;
  if (std::sscanf(line.c_str(), "-Y %d +X %d", &h, &w) != 2 || w < 1 || h < 1 || w > 8192 || h > 8192)
    return fail("invalid HDR resolution (expected -Y height +X width)");
  std::vector<Rgb> decoded((size_t)w*h);
  std::vector<unsigned char> scan((size_t)w*4);
  for (int row=0; row<h; ++row) {
    unsigned char head[4]{};
    in.read(reinterpret_cast<char *>(head), 4);
    if (!in) return fail("truncated HDR scanline header");
    if (w < 8 || w > 32767 || head[0] != 2 || head[1] != 2 || (head[2]&128) || ((head[2]<<8)|head[3]) != w)
      return fail("malformed or unsupported HDR scanline encoding");
    for (int channel=0; channel<4; ++channel) {
      int x=0;
      while (x<w) {
        unsigned char code=0; in.read(reinterpret_cast<char *>(&code),1);
        if (!in || code==0) return fail("malformed HDR run-length data");
        if (code>128) {
          unsigned char value=0; in.read(reinterpret_cast<char *>(&value),1);
          int count=code-128;
          if (!in || count>w-x) return fail("invalid HDR run length");
          for (int i=0;i<count;++i) scan[(size_t)(x+i)*4+channel]=value;
          x+=count;
        } else {
          int count=code;
          if (count>w-x) return fail("invalid HDR literal length");
          for (int i=0;i<count;++i) in.read(reinterpret_cast<char *>(&scan[(size_t)(x+i)*4+channel]),1);
          if (!in) return fail("truncated HDR literal data");
          x+=count;
        }
      }
    }
    for (int x=0;x<w;++x) {
      const unsigned char *p=&scan[(size_t)x*4];
      const float scale = p[3] ? std::ldexp(1.0f, (int)p[3] - (128 + 8)) : 0.0f;
      decoded[(size_t)row*w+x] = {std::clamp(p[0]*scale,0.0f,1.0f), std::clamp(p[1]*scale,0.0f,1.0f), std::clamp(p[2]*scale,0.0f,1.0f)};
    }
  }
  pixels=std::move(decoded); width=w; height=h; return true;
}

inline Rgb sample_equirectangular(const std::vector<Rgb> &pixels, int width, int height,
                                  float x, float y, float z)
{
  if (width < 1 || height < 1 || pixels.size() != (size_t)width * height)
    return procedural_sky(x, y, z);
  const float length = std::sqrt(x*x + y*y + z*z);
  if (length < 0.00001f) return procedural_sky(0, 0, 1);
  const float u = std::atan2(z, x) / 6.2831853f + 0.5f;
  const float v = 0.5f - std::asin(std::clamp(y / length, -1.0f, 1.0f)) / 3.14159265f;
  const int px = std::clamp((int)(u * width), 0, width - 1);
  const int py = std::clamp((int)(v * height), 0, height - 1);
  return pixels[(size_t)py * width + px];
}

inline SceneDoc make_scene()
{
  SceneDoc s; s.reset();
  s.environment.sunElevation=5; s.environment.sunAzimuth=42; s.environment.sunIntensity=0.32f;
  s.environment.ambientColor={0.28f,0.36f,0.52f}; s.environment.groundColor={0.12f,0.13f,0.16f};
  s.environment.ambientIntensity=0.95f; s.environment.skyTop={0.055f,0.095f,0.19f};
  s.environment.skyHorizon={0.30f,0.39f,0.49f}; s.environment.fogEnabled=true;
  s.environment.fogColor={0.24f,0.29f,0.38f}; s.environment.fogStart=38; s.environment.fogEnd=105;
  s.shadingMode=0; s.matcapPreset=1; s.viewTarget={0,1.6f,-10.0f}; s.viewDistance=17;
  auto box=[&](const char *name,float x,float y,float z,float sx,float sy,float sz,Rgb color,const char *tag) {
    int id=s.add_node(name,"Box"); Node *n=s.find(id); n->pos[0]=x;n->pos[1]=y;n->pos[2]=z;
    n->scale[0]=sx;n->scale[1]=sy;n->scale[2]=sz;n->color={color[0],color[1],color[2],1};n->useColor=true;n->tags=tag;return id;
  };
  // Road top is Y=0.02; sidewalk bottoms meet it at their edges and rise to Y=0.18.
  box("Asphalt intersection",0,-0.064f,0,5/0.7f,0.12f,5/0.7f,{0.12f,0.14f,0.17f},"ground");
  box("North street",0,-0.064f,-20,5/0.7f,0.12f,15/0.7f,{0.12f,0.14f,0.17f},"ground");
  box("East street",20,-0.064f,0,15/0.7f,0.12f,5/0.7f,{0.12f,0.14f,0.17f},"ground");
  box("West sidewalk",-7.3f,0.10f,0,2.3f/0.7f,0.08f/0.7f,13/0.7f,{0.30f,0.31f,0.33f},"ground");
  box("East sidewalk",7.3f,0.10f,0,2.3f/0.7f,0.08f/0.7f,13/0.7f,{0.30f,0.31f,0.33f},"ground");
  box("North sidewalk",0,0.10f,-7.3f,5/0.7f,0.08f/0.7f,2.3f/0.7f,{0.30f,0.31f,0.33f},"ground");
  box("South sidewalk",0,0.10f,7.3f,5/0.7f,0.08f/0.7f,2.3f/0.7f,{0.30f,0.31f,0.33f},"ground");
  const float buildings[8][6]={{-13,5,-12,5,5,7},{13,7,-13,5,7,6},{-14,4,2,5,4,8},{14,6,3,5,6,7},{-11,8,16,6,8,6},{10,5,16,6,5,6},{-25,5,-7,5,5,8},{25,6,-7,5,6,8}};
  const Rgb walls[8]={{0.34f,0.37f,0.42f},{0.39f,0.35f,0.32f},{0.28f,0.34f,0.40f},{0.40f,0.40f,0.37f},{0.34f,0.32f,0.36f},{0.31f,0.38f,0.39f},{0.36f,0.34f,0.31f},{0.29f,0.34f,0.40f}};
  for(int i=0;i<8;++i) {
    const auto &b=buildings[i]; const std::string name="Building "+std::to_string(i+1);
    const float buildingY=0.18f+0.7f*b[4];
    box(name.c_str(),b[0],buildingY,b[2],b[3],b[4],b[5],walls[i],"solid building");
    const float roofY=buildingY+0.7f*b[4];
    box((name+" cornice").c_str(),b[0],roofY+0.7f*0.18f,b[2],b[3]*1.04f,0.18f,b[5]*1.04f,{0.52f,0.52f,0.50f},"architecture");
    box((name+" window band").c_str(),b[0],buildingY+0.5f,b[2]+0.7f*b[5]+0.068f,b[3]*0.82f,0.18f,0.04f,{0.13f,0.20f,0.27f},"architecture");
  }
  const float lamps[4][2]={{-8,-8},{8,-8},{-8,8},{8,8}};
  for(int i=0;i<4;++i) {
    box(("Lamp post "+std::to_string(i+1)).c_str(),lamps[i][0],2.3f,lamps[i][1],0.09f,2.3f,0.09f,{0.16f,0.17f,0.19f},"prop");
    int id=s.add_node(("Warm streetlamp "+std::to_string(i+1)).c_str(),"Light");
    Node *l=s.find(id);l->pos[0]=lamps[i][0];l->pos[1]=4.5f;l->pos[2]=lamps[i][1];l->light.color={1.0f,0.55f,0.28f};l->light.intensity=5.0f;l->light.range=13.0f;
  }
  box("Crate A",-4,0.65f,-5,0.65f,0.65f,0.65f,{0.38f,0.25f,0.15f},"prop");
  box("Crate B",4,0.65f,5,0.65f,0.65f,0.65f,{0.38f,0.25f,0.15f},"prop");
  for(int i=0;i<4;++i) box(("Bollard "+std::to_string(i+1)).c_str(),-5.8f+i*0.9f,0.65f,8.7f,0.18f,0.65f,0.18f,{0.25f,0.29f,0.32f},"prop");
  int player=s.add_node("Player","Capsule"); s.find(player)->pos[1]=0.9f; s.find(player)->pos[2]=2.0f;
  s.find(player)->scale[0]=s.find(player)->scale[1]=s.find(player)->scale[2]=1.0f; s.find(player)->tags="player";
  s.nextId=std::max(s.nextId,player+1);
  return s;
}
} // namespace CityWalk
