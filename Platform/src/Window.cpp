#include <Platform/Window.h>
#include <Core/Debug.h>
#include <algorithm>

using namespace Nova;

bool Window::Init(int w, int h, const char* title) 
{
    if (!glfwInit()) 
    {
        Debug::LogError("Failed to initialize GLFW");
        return false;
    }

    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);

    m_window = glfwCreateWindow(w, h, title, nullptr, nullptr);
    if (!m_window) 
    {
        Debug::LogError("Failed to create GLFW window");
        glfwTerminate();
        return false;
    }

    glfwMakeContextCurrent(m_window);
    Debug::LogInfo("GLFW window created");

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) 
    {
        Debug::LogError("Failed to initialize GLAD");
        return false;
    }

    Debug::LogInfo("GLAD initialized");
    return true;
}

void Window::Exit() 
{
    if (m_window) 
    {
        glfwDestroyWindow(m_window);
        m_window = nullptr;
    }
    glfwTerminate();
    Debug::LogInfo("Window destroyed");
}

void Window::PollEvents() 
{
    glfwPollEvents();
}

bool Window::ShouldClose() 
{
    return glfwWindowShouldClose(m_window);
}

void Window::SwapBuffers() 
{
    glfwSwapBuffers(m_window);
}

int Window::GetWidth() 
{
    int w = 0;
    glfwGetWindowSize(m_window, &w, NULL);
    return w;
}

int Window::GetHeight() 
{
    int h = 0;
    glfwGetWindowSize(m_window, NULL, &h);
    return h;
}

void Window::GetSize(int* w, int* h) 
{
    glfwGetWindowSize(m_window, w, h);
}

void Window::SetSize(int w, int h)
{
    if (m_window && w > 0 && h > 0)
        glfwSetWindowSize(m_window, w, h);
}

void Window::SetResizable(bool resizable)
{
    if (m_window)
        glfwSetWindowAttrib(m_window, GLFW_RESIZABLE, resizable ? GLFW_TRUE : GLFW_FALSE);
}

void Window::SetWindowMode(int mode, int windowedW, int windowedH)
{
    if (!m_window)
        return;

    if (mode == 1) // Fullscreen
    {
        GLFWmonitor* mon = glfwGetPrimaryMonitor();
        const GLFWvidmode* vm = mon ? glfwGetVideoMode(mon) : nullptr;
        int targetW = vm ? vm->width : windowedW;
        int targetH = vm ? vm->height : windowedH;
        int refresh = vm ? vm->refreshRate : GLFW_DONT_CARE;
        glfwSetWindowMonitor(m_window, mon, 0, 0, targetW, targetH, refresh);
    }
    else if (mode == 2) // Borderless Fullscreen
    {
        GLFWmonitor* mon = glfwGetPrimaryMonitor();
        const GLFWvidmode* vm = mon ? glfwGetVideoMode(mon) : nullptr;
        int targetW = vm ? vm->width : windowedW;
        int targetH = vm ? vm->height : windowedH;
        glfwSetWindowAttrib(m_window, GLFW_DECORATED, GLFW_FALSE);
        glfwSetWindowMonitor(m_window, nullptr, 0, 0, targetW, targetH, GLFW_DONT_CARE);
    }
    else // Windowed
    {
        glfwSetWindowAttrib(m_window, GLFW_DECORATED, GLFW_TRUE);
        int posX = 100;
        int posY = 100;
        if (GLFWmonitor* mon = glfwGetPrimaryMonitor())
        {
            if (const GLFWvidmode* vm = glfwGetVideoMode(mon))
            {
                posX = std::max(0, (vm->width - windowedW) / 2);
                posY = std::max(30, (vm->height - windowedH) / 2);
            }
        }
        glfwSetWindowMonitor(m_window, nullptr, posX, posY, windowedW, windowedH, GLFW_DONT_CARE);
    }
}

void Window::GetFramebufferSize(int* w, int* h)
{
    if (m_window)
        glfwGetFramebufferSize(m_window, w, h);
}