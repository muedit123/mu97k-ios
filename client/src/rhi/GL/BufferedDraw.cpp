// Sin PCH: las funciones modernas se resuelven con glad, no GL/gl.h.
#include "platform/GL/glad.h"
#include "rhi/GL/ProfileUploads.h"
#undef glBufferData
#define glBufferData(...) ::ProfileUploadGL::BufferData(glad_glBufferData,__VA_ARGS__)

#include "platform/GLFunctions.h"
#include "render/BufferedDraw.h"
#include "rhi/Api.h"
#include "rhi/GL/FragmentPipeline.h"
#include "rhi/GL/ShadowMap.h"
#include "rhi/GL/ProfileQueries.h"
#include "render/Gfx.h"
#include "render/RenderProfile.h"
#include "render/RenderState.h"
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <vector>

extern "C" void DbgLogPublic(const char*);
#ifdef MU_MOBILE
extern "C" void BufferedDrawGL_BeginFrame();
#endif
namespace BufferedDraw::GL {
namespace {
// Modos de primitiva con la numeración de OpenGL 1.1 (0..9). Los que no
// existen en 3.3 core (quads, quad strip, polígono) se convierten acá.
enum Mode : unsigned { Points=0, Lines=1, LineLoop=2, LineStrip=3, Triangles=4, TriangleStrip=5, TriangleFan=6, Quads=7, QuadStrip=8, Polygon=9 };
GLuint program=0,buffer=0,array=0,quadBuffer=0;
std::size_t quadCapacity=0;
bool failed=false;
#ifdef MU_MOBILE
unsigned mobileLastFrameDraws = 0;
unsigned mobileCurrFrameDraws = 0;
#endif
// DESVIACION: los envíos generales escriben en un buffer circular con mapeo
// no sincronizado, en vez de pedir almacenamiento nuevo con glBufferData en
// cada uno. Al llenarse se huérfana entero, como hacía cada glBufferData.
constexpr std::size_t RingBytes=4u<<20;
std::size_t ringCapacity=0,ringUsed=0;
// Devuelve el primer vértice escrito, o -1 si el mapeo falló.
GLint RingWrite(const Vertex* data,std::size_t count) {
    const std::size_t bytes=count*sizeof(Vertex);
    if(bytes>ringCapacity || ringUsed+bytes>ringCapacity) {
        ringCapacity=std::max(bytes,RingBytes);ringUsed=0;
        glBufferData(GL_ARRAY_BUFFER,ringCapacity,nullptr,GL_STREAM_DRAW);
    }
    void* destination=glMapBufferRange(GL_ARRAY_BUFFER,ringUsed,bytes,
        GL_MAP_WRITE_BIT|GL_MAP_UNSYNCHRONIZED_BIT|GL_MAP_INVALIDATE_RANGE_BIT);
    if(!destination) return -1;
    std::memcpy(destination,data,bytes);
    RenderProfile::BufferUpload(bytes); // También contar el tramo escrito por mapeo.
    if(!glUnmapBuffer(GL_ARRAY_BUFFER)) { ringCapacity=ringUsed=0;return -1; }
    const GLint first=static_cast<GLint>(ringUsed/sizeof(Vertex));
    ringUsed+=bytes;return first;
}
#ifdef MU_MOBILE
// On GLES 3.0 (no glDrawElementsBaseVertex), expand Quads directly into the
// mapped VBO ring buffer so every draw is a single glDrawArrays with zero VAO
// attribute rebinds and zero client-side pointer copies.
GLint RingWriteQuads(const Vertex* data,std::size_t quads) {
    const std::size_t count=quads*6;
    const std::size_t bytes=count*sizeof(Vertex);
    if(bytes>ringCapacity || ringUsed+bytes>ringCapacity) {
        ringCapacity=std::max(bytes,RingBytes);ringUsed=0;
        glBufferData(GL_ARRAY_BUFFER,ringCapacity,nullptr,GL_STREAM_DRAW);
    }
    void* destination=glMapBufferRange(GL_ARRAY_BUFFER,ringUsed,bytes,
        GL_MAP_WRITE_BIT|GL_MAP_UNSYNCHRONIZED_BIT|GL_MAP_INVALIDATE_RANGE_BIT);
    if(!destination) return -1;
    Vertex* dst=static_cast<Vertex*>(destination);
    for(std::size_t q=0;q<quads;++q) {
        const Vertex* s=data+q*4;
        Vertex* d=dst+q*6;
        d[0]=s[0];d[1]=s[1];d[2]=s[2];
        d[3]=s[0];d[4]=s[2];d[5]=s[3];
    }
    RenderProfile::BufferUpload(bytes);
    if(!glUnmapBuffer(GL_ARRAY_BUFFER)) { ringCapacity=ringUsed=0;return -1; }
    const GLint first=static_cast<GLint>(ringUsed/sizeof(Vertex));
    ringUsed+=bytes;return first;
}
#endif
bool bound=false;
GLuint boundProgram=0,boundArray=0,boundBuffer=0;
// DESVIACION: compartir la propiedad del pipeline entre geometría general
// y mallas indexadas. Suspend olvida los bindings para que otro productor
// pueda usar el dispositivo; el próximo envío vuelve a ligar los suyos.
void BindPipeline(GLuint nextProgram,GLuint nextArray,GLuint nextBuffer) {
    if (!bound) { bound=true;boundProgram=boundArray=boundBuffer=0; }
    if (boundProgram!=nextProgram) { RenderProfileGL::ObserveProgram(nextProgram);glUseProgram(nextProgram);boundProgram=nextProgram; }
    if (boundArray!=nextArray) { glBindVertexArray(nextArray);boundArray=nextArray; }
    if (boundBuffer!=nextBuffer) { glBindBuffer(GL_ARRAY_BUFFER,nextBuffer);boundBuffer=nextBuffer; }
}
#ifndef MU_MOBILE
// DESVIACION: cada quad conserva los triángulos 0-1-2 y 0-2-3 sin duplicar
// sus vértices en el buffer de envío.
void EnsureQuadIndices(std::size_t count) {
    if (quadCapacity>=count) return;
    quadCapacity=std::max(count,std::max(std::size_t(256),quadCapacity*2));
    std::vector<unsigned> indices;indices.reserve(quadCapacity*6);
    for (std::size_t q=0;q<quadCapacity;++q) {
        const unsigned v=static_cast<unsigned>(q*4);
        indices.insert(indices.end(),{v,v+1,v+2,v,v+2,v+3});
    }
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,indices.size()*sizeof(unsigned),indices.data(),GL_STATIC_DRAW);
}
#endif
const char* vertexBody=R"GLSL(layout(location=0) in vec3 aPosition;
layout(location=1) in vec4 aColor;
layout(location=2) in vec4 aUV;
void main() {
    vec4 position=vec4(aPosition,1.0);
    gl_Position=uModelViewProjection*position;
    vColor=clamp(aColor,0.0,1.0);
    vUV=uTextureMatrix*aUV;
    vFogDistance=abs((uModelView*position).z);
}
)GLSL";
}
bool Initialize() {
    if (program) return true;
    if (failed || !Platform::GL33Ready()) return false;
    program=FragmentPipelineGL::Create(vertexBody);
    if (!program) { failed=true;return false; }
    glGenBuffers(1,&buffer);glGenBuffers(1,&quadBuffer);glGenVertexArrays(1,&array);
    glBindVertexArray(array);glBindBuffer(GL_ARRAY_BUFFER,buffer);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,quadBuffer);
    glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)offsetof(Vertex,position));
    glEnableVertexAttribArray(1);glVertexAttribPointer(1,4,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)offsetof(Vertex,color));
    glEnableVertexAttribArray(2);glVertexAttribPointer(2,4,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)offsetof(Vertex,uv));
    glBindVertexArray(0);
    bound=false;
    if (!buffer || !quadBuffer || !array || glGetError()!=GL_NO_ERROR) { Release();failed=true;return false; }
    // Contexto nuevo: el estado en CPU arranca igual que el del dispositivo.
    Gfx::ResetState();
    return true;
}
void Release() {
    if (array) glDeleteVertexArrays(1,&array);
    if (buffer) glDeleteBuffers(1,&buffer);
    if (quadBuffer) glDeleteBuffers(1,&quadBuffer);
    ringCapacity=ringUsed=0;
#ifdef MU_MOBILE
    mobileLastFrameDraws = mobileCurrFrameDraws = 0;
#endif
    if (program) FragmentPipelineGL::Release(program);
    array=buffer=program=quadBuffer=0;quadCapacity=0;failed=false;
    bound=false;boundProgram=boundArray=boundBuffer=0;
}
void Submit(unsigned mode,const Vertex* vertices,std::size_t count) {
    if (!program || count == 0) return;
    // DESVIACION: sombras proyectadas (opción), guardar lo que proyecta.
    if (ShadowMapGL::Capturing()) ShadowMapGL::CaptureImmediate(mode,vertices,count);
    BindPipeline(program,array,buffer);FragmentPipelineGL::Apply(program);
#ifdef MU_MOBILE
    ++mobileCurrFrameDraws;
    if (mode==Quads) {
        const std::size_t quads=count/4;
        if (quads==0) return;
        GLint first=RingWriteQuads(vertices,quads);
        if (first<0) {
            static std::vector<Vertex> fallback;
            fallback.resize(quads*6);
            for (std::size_t q=0;q<quads;++q) {
                const Vertex* s=vertices+q*4; Vertex* d=fallback.data()+q*6;
                d[0]=s[0];d[1]=s[1];d[2]=s[2]; d[3]=s[0];d[4]=s[2];d[5]=s[3];
            }
            glBufferData(GL_ARRAY_BUFFER,fallback.size()*sizeof(Vertex),fallback.data(),GL_STREAM_DRAW);
            ringCapacity=ringUsed=0;
            first=0;
        }
        RenderProfile::Draw(quads*6);
        glDrawArrays(GL_TRIANGLES,first,static_cast<GLsizei>(quads*6));
    } else {
        GLint first=RingWrite(vertices,count);
        if (first<0) {
            glBufferData(GL_ARRAY_BUFFER,count*sizeof(Vertex),vertices,GL_STREAM_DRAW);
            ringCapacity=ringUsed=0;
            first=0;
        }
        RenderProfile::Draw(count);
        glDrawArrays(mode,first,static_cast<GLsizei>(count));
    }
#else
    GLint first=RingWrite(vertices,count);
    if(first<0) {
        // Respaldo: el envío completo como antes.
        glBufferData(GL_ARRAY_BUFFER,count*sizeof(Vertex),vertices,GL_STREAM_DRAW);first=0;
    }
    if (mode==Quads) {
        const std::size_t quads=count/4;
        RenderProfile::Draw(quads*6);
        EnsureQuadIndices(quads);
        if (glDrawElementsBaseVertex) {
            glDrawElementsBaseVertex(GL_TRIANGLES,static_cast<GLsizei>(quads*6),GL_UNSIGNED_INT,nullptr,first);
        } else {
            const auto baseOffset = static_cast<std::uintptr_t>(first) * sizeof(Vertex);
            glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(baseOffset+offsetof(Vertex,position)));
            glVertexAttribPointer(1,4,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(baseOffset+offsetof(Vertex,color)));
            glVertexAttribPointer(2,4,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(baseOffset+offsetof(Vertex,uv)));
            glDrawElements(GL_TRIANGLES,static_cast<GLsizei>(quads*6),GL_UNSIGNED_INT,nullptr);
            glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,position)));
            glVertexAttribPointer(1,4,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,color)));
            glVertexAttribPointer(2,4,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,uv)));
        }
    } else {
        RenderProfile::Draw(count);
        glDrawArrays(mode,first,(GLsizei)count);
    }
#endif
}
// Otro productor puede usar el dispositivo: el próximo envío vuelve a ligar.
void Suspend() { bound=false;boundProgram=boundArray=boundBuffer=0; }
// DESVIACION: compartir la propiedad también con el shader de skinning.
void Activate(unsigned shader,unsigned nextArray,unsigned nextBuffer) { BindPipeline(shader,nextArray,nextBuffer); }
void DrawIndexed(unsigned meshArray,unsigned meshBuffer,const Vertex* vertices,std::size_t count,std::size_t indices) {
    if (!program) return;
    BindPipeline(program,meshArray,meshBuffer);FragmentPipelineGL::Apply(program);
    glBufferData(GL_ARRAY_BUFFER,count*sizeof(Vertex),vertices,GL_STREAM_DRAW);
    RenderProfile::Draw(indices);
#ifdef MU_MOBILE
    ++mobileCurrFrameDraws;
#endif
    glDrawElements(GL_TRIANGLES,static_cast<GLsizei>(indices),GL_UNSIGNED_INT,nullptr);
}
#ifdef MU_MOBILE
void BeginFrame() {
    mobileLastFrameDraws = mobileCurrFrameDraws;
    mobileCurrFrameDraws = 0;
}
void GetDiag(unsigned* outProgram, unsigned* outDraws, unsigned* outErr) {
    if (outProgram) *outProgram = program;
    if (outDraws) *outDraws = mobileLastFrameDraws;
    if (outErr) *outErr = static_cast<unsigned>(glGetError());
}
#endif
}
#ifdef MU_MOBILE
extern "C" void BufferedDrawGL_BeginFrame() { BufferedDraw::GL::BeginFrame(); }
extern "C" void BufferedDrawGL_GetDiag(unsigned* outProgram, unsigned* outDraws, unsigned* outErr) {
    BufferedDraw::GL::GetDiag(outProgram, outDraws, outErr);
}
#endif
