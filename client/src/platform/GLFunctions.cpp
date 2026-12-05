// Sin stdafx: glad debe preceder a cualquier header OpenGL del sistema.
#define GLAD_GL_IMPLEMENTATION
#include "platform/GL/glad.h"
#include "platform/GLFunctions.h"
#include <cstring>

namespace Platform {
namespace {
bool ready=false;
const char* error="OpenGL 3.3 core no inicializado";
}
void ResetGL33() { ready=false; }
bool GL33Ready() { return ready; }
const char* GL33Error() { return error; }
bool LoadGL33(GLResolver resolver) {
    ResetGL33();
    error="No se pudo cargar OpenGL 3.3";
    if (!resolver || !gladLoadGL(resolver) || !glGetIntegerv) return false;
    const char* version = glGetString ? reinterpret_cast<const char*>(glGetString(GL_VERSION)) : nullptr;
    const bool isGLES = version && std::strncmp(version, "OpenGL ES", 9) == 0;
    if (isGLES) {
        error="Se requiere OpenGL ES 3.0 o superior";
        if (!GLAD_GL_VERSION_3_0) return false;
        // GLES 3.0 ofrece samplers en el núcleo; glad sólo los carga si ve 3.3.
        if (!glad_glGenSamplers) glad_glGenSamplers = reinterpret_cast<PFNGLGENSAMPLERSPROC>(resolver("glGenSamplers"));
        if (!glad_glDeleteSamplers) glad_glDeleteSamplers = reinterpret_cast<PFNGLDELETESAMPLERSPROC>(resolver("glDeleteSamplers"));
        if (!glad_glBindSampler) glad_glBindSampler = reinterpret_cast<PFNGLBINDSAMPLERPROC>(resolver("glBindSampler"));
        if (!glad_glSamplerParameteri) glad_glSamplerParameteri = reinterpret_cast<PFNGLSAMPLERPARAMETERIPROC>(resolver("glSamplerParameteri"));
        if (!glad_glSamplerParameterf) glad_glSamplerParameterf = reinterpret_cast<PFNGLSAMPLERPARAMETERFPROC>(resolver("glSamplerParameterf"));
        // Android's eglGetProcAddress returns a non-NULL stub for glDrawElementsBaseVertex
        // even on OpenGL ES 3.0/3.1 contexts where it is unsupported (GLES 3.2 only).
        glad_glDrawElementsBaseVertex = nullptr;
    } else {
        if (!GLAD_GL_VERSION_3_3) return false;
        GLint profile=0,flags=0;
        glGetIntegerv(GL_CONTEXT_PROFILE_MASK,&profile);
        glGetIntegerv(GL_CONTEXT_FLAGS,&flags);
        error="Se requiere un contexto OpenGL 3.3 core";
        if (!(profile & GL_CONTEXT_CORE_PROFILE_BIT)) return false;
        (void)flags;
    }
    // También validar las entradas que necesitarán buffers, VAO y shaders;
    // una versión publicada no sustituye a un puntero disponible del driver.
    error="El controlador no ofrece las funciones OpenGL requeridas";
    if (!glGetError ||
        !glGenBuffers || !glBindBuffer || !glBufferData || !glBufferSubData || !glDeleteBuffers ||
        !glGenVertexArrays || !glBindVertexArray || !glDeleteVertexArrays ||
        !glCreateShader || !glShaderSource || !glCompileShader || !glGetShaderiv || !glGetShaderInfoLog || !glDeleteShader ||
        !glCreateProgram || !glAttachShader || !glLinkProgram || !glGetProgramiv || !glGetProgramInfoLog || !glUseProgram || !glDeleteProgram ||
        !glGetUniformLocation || !glUniformMatrix4fv || !glUniform1i ||
        !glEnableVertexAttribArray || !glVertexAttribPointer || !glDrawElements || !glDrawArrays) return false;
    ready=true; error="";
    return true;
}
}
