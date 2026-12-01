#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <stdio.h>

static int egl_error(const char *operation)
{
    fprintf(stderr, "%s failed, EGL error %#x\n", operation, eglGetError());
    return 1;
}

int main(void)
{
    EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGLint major, minor, count;
    if (display == EGL_NO_DISPLAY || !eglInitialize(display, &major, &minor))
        return egl_error("eglInitialize");
    printf("EGL %d.%d, vendor %s\n%s\n", major, minor,
           eglQueryString(display, EGL_VENDOR), eglQueryString(display, EGL_EXTENSIONS));

    if (!eglGetConfigs(display, NULL, 0, &count))
        return egl_error("eglGetConfigs");
    printf("EGL config count %d\n", count);

    static const EGLint desired[] = {
        EGL_SURFACE_TYPE, EGL_PBUFFER_BIT | EGL_WINDOW_BIT,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_NONE,
    };
    EGLConfig config;
    if (!eglChooseConfig(display, desired, &config, 1, &count) || !count)
        return egl_error("eglChooseConfig with RGBA8888");
    EGLint visual;
    eglGetConfigAttrib(display, config, EGL_NATIVE_VISUAL_ID, &visual);
    printf("EGL visual %#x\n", visual);

    static const EGLint size[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
    EGLSurface buffer = eglCreatePbufferSurface(display, config, size);
    if (buffer == EGL_NO_SURFACE)
        return egl_error("eglCreatePbufferSurface");
    static const EGLint client[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    EGLContext context = eglCreateContext(display, config, EGL_NO_CONTEXT, client);
    if (context == EGL_NO_CONTEXT || !eglMakeCurrent(display, buffer, buffer, context))
        return egl_error("eglMakeCurrent");
    printf("GL vendor %s, renderer %s, version %s\n",
           glGetString(GL_VENDOR), glGetString(GL_RENDERER), glGetString(GL_VERSION));
    glClearColor(1.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    GLubyte pixel[4] = {0};
    glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    GLenum gl_error = glGetError();
    printf("RGBA %u %u %u %u, GL error %#x\n",
           pixel[0], pixel[1], pixel[2], pixel[3], gl_error);
    return gl_error || pixel[0] != 255 || pixel[1] || pixel[2] || pixel[3] != 255;
}
