#include "gltf_loader.h"
#include <netImgui/nlohmann_json/json.hpp>
#include <algorithm>
#include <cstring>
#include <cmath>
#include <fstream>
#include <limits>

using Json = nlohmann::json;
namespace {
uint32_t u32(const unsigned char *p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
size_t component_size(int type) { return type == 5121 ? 1 : type == 5123 ? 2 : type == 5125 || type == 5126 ? 4 : 0; }
float read_float(const unsigned char *p) { float v; std::memcpy(&v, p, 4); return v; }
uint32_t read_index(const unsigned char *p, int type) { if (type == 5121) return p[0]; if (type == 5123) return uint32_t(p[0]) | uint32_t(p[1]) << 8; return u32(p); }
}
size_t GltfModel::vertex_count() const { size_t n=0; for (const auto &m:meshes) n+=m.positions.size(); return n; }
size_t GltfModel::triangle_count() const { size_t n=0; for (const auto &m:meshes) n+=m.indices.size()/3; return n; }
bool load_glb(const std::string &file, GltfModel &out, std::string *error)
{
  auto fail=[&](const std::string &message) { if(error) *error=message; return false; };
  try {
    std::ifstream in(file,std::ios::binary|std::ios::ate);
    if(!in) return fail("Cannot open GLB file: "+file);
    auto length=in.tellg();
    if(length<20) return fail("GLB is truncated: header or chunks are missing");
    if(uint64_t(length)>512ull*1024*1024) return fail("GLB exceeds the 512 MiB safety limit");
    std::vector<unsigned char> bytes((size_t)length); in.seekg(0); in.read((char*)bytes.data(),length);
    if(!in) return fail("Cannot read complete GLB file");
    if(u32(bytes.data())!=0x46546c67) return fail("Invalid GLB magic; expected glTF");
    if(u32(bytes.data()+4)!=2) return fail("Unsupported GLB version; expected glTF 2.0");
    if(u32(bytes.data()+8)!=bytes.size()) return fail("GLB declared length does not match file size");
    size_t offset=12; std::string jsonText; const unsigned char *bin=nullptr; size_t binSize=0;
    while(offset+8<=bytes.size()) {
      uint32_t chunkSize=u32(bytes.data()+offset), chunkType=u32(bytes.data()+offset+4); offset+=8;
      if(chunkSize>bytes.size()-offset) return fail("GLB chunk extends beyond end of file");
      if(chunkType==0x4e4f534a && jsonText.empty()) jsonText.assign((const char*)bytes.data()+offset,chunkSize);
      else if(chunkType==0x004e4942 && !bin) { bin=bytes.data()+offset; binSize=chunkSize; }
      offset+=chunkSize;
    }
    if(offset!=bytes.size()) return fail("GLB has an incomplete chunk header");
    if(jsonText.empty()) return fail("GLB is missing its JSON chunk");
    Json root=Json::parse(jsonText);
    if(root.value("asset",Json::object()).value("version",std::string())!="2.0") return fail("File is not glTF 2.0");
    if(!root.contains("buffers") || root.at("buffers").empty()) return fail("GLB has no buffer data");
    if(!bin) return fail("GLB is missing its binary BIN chunk");
    const auto &views=root.at("bufferViews"), &accessors=root.at("accessors");
    auto accessor_ptr=[&](int index, int expectedType, size_t &count, size_t &stride, int &component)->const unsigned char* {
      if(index<0 || index>=(int)accessors.size()) throw std::runtime_error("accessor index is out of range");
      const auto &a=accessors.at(index); int viewIndex=a.at("bufferView").get<int>();
      if(viewIndex<0 || viewIndex>=(int)views.size()) throw std::runtime_error("bufferView index is out of range");
      const auto &v=views.at(viewIndex);
      if(v.value("buffer",0)!=0) throw std::runtime_error("only the GLB embedded buffer is supported");
      if(a.contains("sparse")) throw std::runtime_error("sparse accessors are not supported");
      component=a.at("componentType").get<int>();
      size_t unit=component_size(component); if(!unit) throw std::runtime_error("unsupported accessor component type");
      std::string type=a.at("type").get<std::string>();
      if(type!="VEC3" && type!="SCALAR") throw std::runtime_error("only VEC3 and SCALAR accessors are supported");
      if(expectedType==3 && type!="VEC3") throw std::runtime_error("position/normal accessor must be VEC3");
      if(expectedType==1 && type!="SCALAR") throw std::runtime_error("index accessor must be SCALAR");
      count=a.at("count").get<size_t>(); size_t components=type=="VEC3"?3:1;
      stride=v.value("byteStride",unit*components); size_t start=v.value("byteOffset",size_t(0))+a.value("byteOffset",size_t(0));
      size_t need=count?((count-1)*stride+unit*components):0;
      size_t viewStart=v.value("byteOffset",size_t(0));
      size_t viewLength=v.at("byteLength").get<size_t>();
      if(viewStart>binSize || viewLength>binSize-viewStart || start>binSize || need>binSize-start ||
         start<viewStart || need>viewStart+viewLength-start || stride<unit*components)
        throw std::runtime_error("accessor reads outside its GLB bufferView");
      return bin+start;
    };
    GltfModel parsed;
    const auto &meshes=root.at("meshes");
    for(size_t meshIndex=0; meshIndex<meshes.size(); ++meshIndex) {
      const auto &source=meshes.at(meshIndex);
      Json nodeTransform=Json::object();
      if(root.contains("nodes")) for(const auto &node:root.at("nodes"))
        if(node.value("mesh",-1)==(int)meshIndex) { nodeTransform=node; break; }
      auto transformPoint=[&](std::array<float,3> value, bool direction) {
        if(nodeTransform.contains("matrix")) {
          const auto m=nodeTransform.at("matrix");
          return std::array<float,3>{m[0].get<float>()*value[0]+m[4].get<float>()*value[1]+m[8].get<float>()*value[2]+(direction?0:m[12].get<float>()),
            m[1].get<float>()*value[0]+m[5].get<float>()*value[1]+m[9].get<float>()*value[2]+(direction?0:m[13].get<float>()),
            m[2].get<float>()*value[0]+m[6].get<float>()*value[1]+m[10].get<float>()*value[2]+(direction?0:m[14].get<float>())};
        }
        std::array<float,3> scale{1,1,1}, translation{0,0,0}; std::array<float,4> q{0,0,0,1};
        if(nodeTransform.contains("scale")) scale=nodeTransform.at("scale").get<std::array<float,3>>();
        if(nodeTransform.contains("translation")) translation=nodeTransform.at("translation").get<std::array<float,3>>();
        if(nodeTransform.contains("rotation")) q=nodeTransform.at("rotation").get<std::array<float,4>>();
        float x=value[0]*scale[0], y=value[1]*scale[1], z=value[2]*scale[2];
        float tx=2*(q[1]*z-q[2]*y), ty=2*(q[2]*x-q[0]*z), tz=2*(q[0]*y-q[1]*x);
        std::array<float,3> result{x+q[3]*tx+(q[1]*tz-q[2]*ty),y+q[3]*ty+(q[2]*tx-q[0]*tz),z+q[3]*tz+(q[0]*ty-q[1]*tx)};
        if(!direction) for(int axis=0;axis<3;++axis) result[axis]+=translation[axis];
        return result;
      };
      for(const auto &primitive:source.at("primitives")) {
        if(primitive.value("mode",4)!=4) continue;
        if(!primitive.contains("attributes") || !primitive.at("attributes").contains("POSITION")) throw std::runtime_error("mesh primitive is missing POSITION");
        GltfMesh mesh; size_t count=0,stride=0; int component=0;
        const unsigned char *p=accessor_ptr(primitive.at("attributes").at("POSITION").get<int>(),3,count,stride,component);
        if(component!=5126) throw std::runtime_error("POSITION must use float components");
        mesh.positions.reserve(count);
        for(size_t i=0;i<count;++i) mesh.positions.push_back({read_float(p+i*stride),read_float(p+i*stride+4),read_float(p+i*stride+8)});
        mesh.normals.resize(count,{0,1,0});
        if(primitive.at("attributes").contains("NORMAL")) {
          p=accessor_ptr(primitive.at("attributes").at("NORMAL").get<int>(),3,count,stride,component);
          if(component!=5126 || count!=mesh.positions.size()) throw std::runtime_error("NORMAL accessor does not match POSITION");
          for(size_t i=0;i<count;++i) mesh.normals[i]={read_float(p+i*stride),read_float(p+i*stride+4),read_float(p+i*stride+8)};
        }
        if(primitive.contains("indices")) {
          p=accessor_ptr(primitive.at("indices").get<int>(),1,count,stride,component);
          if(component!=5123 && component!=5125) throw std::runtime_error("indices must use unsigned 16-bit or 32-bit values");
          mesh.indices.reserve(count); for(size_t i=0;i<count;++i) mesh.indices.push_back(read_index(p+i*stride,component));
        } else { mesh.indices.resize(mesh.positions.size()); for(size_t i=0;i<mesh.indices.size();++i) mesh.indices[i]=(uint32_t)i; }
        if(mesh.indices.size()%3) throw std::runtime_error("triangle index count is not divisible by three");
        for(uint32_t index:mesh.indices) if(index>=mesh.positions.size()) throw std::runtime_error("mesh index is outside the vertex array");
        for(auto &position:mesh.positions) position=transformPoint(position,false);
        for(auto &normal:mesh.normals) { normal=transformPoint(normal,true); float length=std::sqrt(normal[0]*normal[0]+normal[1]*normal[1]+normal[2]*normal[2]); if(length>0.00001f) for(float &v:normal) v/=length; }
        if(primitive.contains("material")) { int m=primitive.at("material").get<int>(); const auto &materials=root.at("materials"); if(m>=0 && m<(int)materials.size() && materials.at(m).contains("pbrMetallicRoughness")) { auto c=materials.at(m).at("pbrMetallicRoughness").value("baseColorFactor",Json::array({1,1,1,1})); for(int k=0;k<4 && k<(int)c.size();++k) mesh.baseColor[k]=c[k].get<float>(); } }
        if(!mesh.positions.empty()) { mesh.boundsMin=mesh.boundsMax=mesh.positions[0]; for(const auto &v:mesh.positions) for(int k=0;k<3;++k) { mesh.boundsMin[k]=std::min(mesh.boundsMin[k],v[k]); mesh.boundsMax[k]=std::max(mesh.boundsMax[k],v[k]); } }
        parsed.meshes.push_back(std::move(mesh));
      }
    }
    if(parsed.meshes.empty()) return fail("GLB contains no supported triangle meshes");
    parsed.boundsMin=parsed.meshes[0].boundsMin; parsed.boundsMax=parsed.meshes[0].boundsMax;
    for(const auto &m:parsed.meshes) for(int k=0;k<3;++k) { parsed.boundsMin[k]=std::min(parsed.boundsMin[k],m.boundsMin[k]); parsed.boundsMax[k]=std::max(parsed.boundsMax[k],m.boundsMax[k]); }
    out=std::move(parsed); if(error) error->clear(); return true;
  } catch(const std::exception &e) { return fail(std::string("Invalid GLB: ")+e.what()); }
}
