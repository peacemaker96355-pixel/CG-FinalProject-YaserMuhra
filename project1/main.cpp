#include <iostream>
#include <cmath>
#include <vector>
#include <string>
#include <direct.h>      // for _getcwd  (Windows only)

#define GLEW_STATIC 
#include <GL/glew.h>
#include <GLFW/glfw3.h>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

// ==========================================
// HELPER: tries 4 different folder locations
// automatically so the path always works
// ==========================================
unsigned char* smartLoad(const char* filename, int& w, int& h, int& ch)
{
    // All possible locations for the assets folder
    std::string attempts[] = {
        std::string("assets/") + filename,   // x64\Debug\assets\
                std::string("../assets/")     + filename,   // one level up
                std::string("../../assets/") + filename,   // two levels up (project root)
                std::string("../../../assets/") + filename  // three levels up
    };

    for (auto& path : attempts)
    {
        unsigned char* data = stbi_load(path.c_str(), &w, &h, &ch, 0);
        if (data)
        {
            std::cout << "[OK]   Loaded: " << path << std::endl;
            return data;
        }
        std::cout << "[FAIL] Not found: " << path << std::endl;
    }
    std::cout << "[ERROR] Could not find: " << filename
        << "  ->  Put the assets folder next to your .exe" << std::endl;
    return nullptr;
}

// --- Window Settings ---
const unsigned int SCR_WIDTH = 1200;
const unsigned int SCR_HEIGHT = 800;

// --- Player & Camera Variables ---
glm::vec3 playerPos = glm::vec3(0.0f, 0.0f, 20.0f);
glm::vec3 cameraFront = glm::vec3(0.0f, 0.0f, -1.0f);
glm::vec3 cameraUp = glm::vec3(0.0f, 1.0f, 0.0f);

bool isThirdPerson = false;
bool cKeyPressed = false;

// --- Physics & Jumping ---
float playerVelocityY = 0.0f;
const float gravity = -25.0f;
const float jumpPower = 12.0f;
bool isGrounded = true;
float playerHeight = 2.5f;

// --- Game Logic (5 Keys & HUD) ---
bool keysCollected[5] = { false, false, false, false, false };
float keyRotations[5] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };

glm::vec3 keyPositions[5] = {
    glm::vec3(0.0f,  2.0f,  25.0f),
    glm::vec3(15.0f, 26.0f, -10.0f),
    glm::vec3(0.0f,  4.5f,   0.0f),
    glm::vec3(-28.0f, 10.5f, -10.0f),
    glm::vec3(-15.0f, 24.0f,  20.0f)
};

bool escapeSequence = false;

// --- Mouse Variables ---
bool firstMouse = true;
float yaw = -90.0f;
float pitch = 0.0f;
float lastX = SCR_WIDTH / 2.0f;
float lastY = SCR_HEIGHT / 2.0f;

// --- Time Variables ---
float deltaTime = 0.0f;
float lastFrame = 0.0f;

// --- Data Structures ---
struct Box {
    glm::vec3 center;
    glm::vec3 size;
    glm::vec3 color;
    glm::vec3 minBounds;
    glm::vec3 maxBounds;
    int type = 0;
};
std::vector<Box> sceneBoxes;

// ==========================================
// SHADERS
// ==========================================
const char* vertexShaderSource = "#version 330 core\n"
"layout (location = 0) in vec3 aPos;\n"
"layout (location = 1) in vec2 aTexCoord;\n"
"out vec3 FragPos;\n"
"out vec2 TexCoord;\n"
"uniform mat4 model;\n"
"uniform mat4 view;\n"
"uniform mat4 projection;\n"
"void main()\n"
"{\n"
"   FragPos = vec3(model * vec4(aPos, 1.0));\n"
"   TexCoord = aTexCoord;\n"
"   gl_Position = projection * view * vec4(FragPos, 1.0);\n"
"}\0";

const char* fragmentShaderSource = "#version 330 core\n"
"out vec4 FragColor;\n"
"in vec3 FragPos;\n"
"in vec2 TexCoord;\n"
"uniform vec3 objectColor;\n"
"uniform int objectType;\n"
"uniform sampler2D ourTexture;\n"
"void main()\n"
"{\n"
"   if (objectType == 1) {\n"
"       float stripeWidth = 0.05;\n"
"       if (mod(TexCoord.x, stripeWidth * 2.0) < stripeWidth)\n"
"           FragColor = vec4(0.8, 0.1, 0.1, 1.0);\n"
"       else\n"
"           FragColor = vec4(0.9, 0.8, 0.1, 1.0);\n"
"   }\n"
"   else if (objectType == 2) {\n"
"       float checkSize = 2.0;\n"
"       bool isEven = mod(floor(FragPos.x / checkSize) + floor(FragPos.z / checkSize), 2.0) == 0.0;\n"
"       FragColor = isEven ? vec4(0.05, 0.05, 0.05, 1.0) : vec4(0.95, 0.95, 0.95, 1.0);\n"
"   }\n"
"   else if (objectType == 3) {\n"
"       float bx = TexCoord.x;\n"
"       float by = TexCoord.y;\n"
"       float border = 0.12;\n"
"       if (bx < border || bx > 1.0 - border || by < border || by > 1.0 - border) {\n"
"           FragColor = vec4(objectColor, 1.0);\n"
"       } else {\n"
"           float cx = (bx - border) / (1.0 - 2.0 * border);\n"
"           float cy = (by - border) / (1.0 - 2.0 * border);\n"
"           vec3 c1 = objectColor * 0.4;\n"
"           vec3 c2 = objectColor * 1.5;\n"
"           float pattern = mod(floor(cx * 4.0) + floor(cy * 3.0), 2.0);\n"
"           FragColor = vec4(mix(c1, c2, pattern), 1.0);\n"
"       }\n"
"   }\n"
"   else if (objectType == 4) {\n"
"       float bandWidth = 0.15;\n"
"       float band = mod(TexCoord.y, bandWidth * 2.0);\n"
"       vec3 dark = objectColor * 0.6;\n"
"       vec3 light = objectColor * 1.2;\n"
"       FragColor = (band < bandWidth) ? vec4(dark, 1.0) : vec4(light, 1.0);\n"
"   }\n"
"   else if (objectType == 5) {\n"
"       FragColor = vec4(objectColor, 1.0);\n"
"   }\n"
"   else if (objectType == 6) {\n"
"       FragColor = texture(ourTexture, TexCoord);\n"
"   }\n"
"   else {\n"
"       FragColor = vec4(objectColor, 1.0);\n"
"   }\n"
"}\n\0";

// --- Function Declarations ---
void framebuffer_size_callback(GLFWwindow* window, int width, int height);
void mouse_callback(GLFWwindow* window, double xpos, double ypos);
void processInput(GLFWwindow* window);
bool checkXZCollision(glm::vec3 nextPos, float& suggestedY);
void createSceneBoxes();
void drawCube(unsigned int VAO, unsigned int modelLoc, unsigned int colorLoc, unsigned int typeLoc, glm::mat4 model, glm::vec3 color, int objType);
void drawRealKey(unsigned int VAO, unsigned int modelLoc, unsigned int colorLoc, unsigned int typeLoc, float rotation, glm::vec3 position);

// ==========================================
// UPDATED: now takes 9 textures
// ==========================================
void drawPhotoFrames(unsigned int VAO, unsigned int modelLoc, unsigned int colorLoc, unsigned int typeLoc, unsigned int* frameTextures);

void addHollowPipeX(float startX, float endX, float y, float z, glm::vec3 color);
void addHollowPipeZ(float startZ, float endZ, float x, float y, glm::vec3 color);

const char* getLetterBits(char c);
void drawText2D(const std::string& text, float startX, float startY, float scale, unsigned int VAO, unsigned int modelLoc, unsigned int colorLoc, unsigned int typeLoc);
void drawText3D(const std::string& text, glm::vec3 startPos, float scale, unsigned int VAO, unsigned int modelLoc, unsigned int colorLoc, unsigned int typeLoc);

int main()
{
    // ==========================================
    // DIAGNOSTIC: print where the .exe looks
    // ==========================================
    char cwd[512];
    if (_getcwd(cwd, sizeof(cwd)))
    {
        std::cout << "======================================" << std::endl;
        std::cout << "Working directory: " << cwd << std::endl;
        std::cout << "Assets must be at: " << cwd << "\\assets\\" << std::endl;
        std::cout << "======================================" << std::endl;
    }

    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(SCR_WIDTH, SCR_HEIGHT, "Digital Circus - Advanced Engine", NULL, NULL);
    glfwMakeContextCurrent(window);
    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
    glfwSetCursorPosCallback(window, mouse_callback);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

    glewExperimental = GL_TRUE;
    glewInit();
    glEnable(GL_DEPTH_TEST);

    unsigned int vertexShader = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vertexShader, 1, &vertexShaderSource, NULL);
    glCompileShader(vertexShader);

    unsigned int fragmentShader = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fragmentShader, 1, &fragmentShaderSource, NULL);
    glCompileShader(fragmentShader);

    unsigned int shaderProgram = glCreateProgram();
    glAttachShader(shaderProgram, vertexShader);
    glAttachShader(shaderProgram, fragmentShader);
    glLinkProgram(shaderProgram);
    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);

    float vertices[] = {
        -0.5f, -0.5f, -0.5f,  0.0f, 0.0f,
         0.5f, -0.5f, -0.5f,  1.0f, 0.0f,
         0.5f,  0.5f, -0.5f,  1.0f, 1.0f,
         0.5f,  0.5f, -0.5f,  1.0f, 1.0f,
        -0.5f,  0.5f, -0.5f,  0.0f, 1.0f,
        -0.5f, -0.5f, -0.5f,  0.0f, 0.0f,

        -0.5f, -0.5f,  0.5f,  0.0f, 0.0f,
         0.5f, -0.5f,  0.5f,  1.0f, 0.0f,
         0.5f,  0.5f,  0.5f,  1.0f, 1.0f,
         0.5f,  0.5f,  0.5f,  1.0f, 1.0f,
        -0.5f,  0.5f,  0.5f,  0.0f, 1.0f,
        -0.5f, -0.5f,  0.5f,  0.0f, 0.0f,

        -0.5f,  0.5f,  0.5f,  1.0f, 0.0f,
        -0.5f,  0.5f, -0.5f,  1.0f, 1.0f,
        -0.5f, -0.5f, -0.5f,  0.0f, 1.0f,
        -0.5f, -0.5f, -0.5f,  0.0f, 1.0f,
        -0.5f, -0.5f,  0.5f,  0.0f, 0.0f,
        -0.5f,  0.5f,  0.5f,  1.0f, 0.0f,

         0.5f,  0.5f,  0.5f,  1.0f, 0.0f,
         0.5f,  0.5f, -0.5f,  1.0f, 1.0f,
         0.5f, -0.5f, -0.5f,  0.0f, 1.0f,
         0.5f, -0.5f, -0.5f,  0.0f, 1.0f,
         0.5f, -0.5f,  0.5f,  0.0f, 0.0f,
         0.5f,  0.5f,  0.5f,  1.0f, 0.0f,

        -0.5f, -0.5f, -0.5f,  0.0f, 1.0f,
         0.5f, -0.5f, -0.5f,  1.0f, 1.0f,
         0.5f, -0.5f,  0.5f,  1.0f, 0.0f,
         0.5f, -0.5f,  0.5f,  1.0f, 0.0f,
        -0.5f, -0.5f,  0.5f,  0.0f, 0.0f,
        -0.5f, -0.5f, -0.5f,  0.0f, 1.0f,

        -0.5f,  0.5f, -0.5f,  0.0f, 1.0f,
         0.5f,  0.5f, -0.5f,  1.0f, 1.0f,
         0.5f,  0.5f,  0.5f,  1.0f, 0.0f,
         0.5f,  0.5f,  0.5f,  1.0f, 0.0f,
        -0.5f,  0.5f,  0.5f,  0.0f, 0.0f,
        -0.5f,  0.5f, -0.5f,  0.0f, 1.0f
    };

    unsigned int VBO, VAO;
    glGenVertexArrays(1, &VAO);
    glGenBuffers(1, &VBO);
    glBindVertexArray(VAO);
    glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);

    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);

    unsigned int modelLoc = glGetUniformLocation(shaderProgram, "model");
    unsigned int viewLoc = glGetUniformLocation(shaderProgram, "view");
    unsigned int projLoc = glGetUniformLocation(shaderProgram, "projection");
    unsigned int colorLoc = glGetUniformLocation(shaderProgram, "objectColor");
    unsigned int typeLoc = glGetUniformLocation(shaderProgram, "objectType");

    glUseProgram(shaderProgram);
    glUniform1i(glGetUniformLocation(shaderProgram, "ourTexture"), 0);

    // ==========================================
    // UPDATED: 9 textures (frame0 .. frame8)
    // ==========================================
    unsigned int frameTextures[9];
    glGenTextures(9, frameTextures);

    const char* texPaths[9] = {
        "assets/frame0.png",   // Wall 0 - Primary frame
        "assets/frame1.png",   // Wall 1 - Primary frame
        "assets/frame2.png",   // Wall 2 - Primary frame
        "assets/frame3.png",   // Wall 3 - Primary frame
        "assets/frame4.png",   // Wall 4 - Primary frame
        "assets/frame5.png",   // Wall 5 - Primary frame
        "assets/frame6.png",   // Wall 6 - Primary frame
        "assets/frame7.png",   // Wall 7 - Primary frame
        "assets/frame8.png"    // Extra - used for secondary frames
    };

    stbi_set_flip_vertically_on_load(true);

    stbi_set_flip_vertically_on_load(true);

    for (int i = 0; i < 9; i++)
    {
        glBindTexture(GL_TEXTURE_2D, frameTextures[i]);

        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

        // Extract just the filename from the path (e.g. "frame0.png")
        std::string fname = std::string(texPaths[i]);
        fname = fname.substr(fname.find_last_of("/\\") + 1);

        int width, height, nrChannels;
        unsigned char* data = smartLoad(fname.c_str(), width, height, nrChannels);
        if (data)
        {
            GLenum format = (nrChannels == 4) ? GL_RGBA : GL_RGB;
            glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, format, GL_UNSIGNED_BYTE, data);
            glGenerateMipmap(GL_TEXTURE_2D);
        }
        else
        {
            // Fill with a bright pink color so missing textures are obvious
            unsigned char pink[3] = { 255, 0, 255 };
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 1, 1, 0, GL_RGB, GL_UNSIGNED_BYTE, pink);
        }
        stbi_image_free(data);
    }

    createSceneBoxes();

    // ==========================================
    // Render Loop
    // ==========================================
    while (!glfwWindowShouldClose(window))
    {
        float currentFrame = static_cast<float>(glfwGetTime());
        deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        processInput(window);

        // --- THE ESCAPE SEQUENCE ---
        if (escapeSequence) {
            glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            glUseProgram(shaderProgram);

            glm::mat4 orthoProj = glm::ortho(0.0f, (float)SCR_WIDTH, 0.0f, (float)SCR_HEIGHT, -1.0f, 1.0f);
            glm::mat4 orthoView = glm::mat4(1.0f);
            glUniformMatrix4fv(projLoc, 1, GL_FALSE, glm::value_ptr(orthoProj));
            glUniformMatrix4fv(viewLoc, 1, GL_FALSE, glm::value_ptr(orthoView));

            drawText2D("YOU WANT TO LEAVE ,", 220.0f, 500.0f, 10.0f, VAO, modelLoc, colorLoc, typeLoc);
            drawText2D("BUT DO U HAVE", 340.0f, 400.0f, 10.0f, VAO, modelLoc, colorLoc, typeLoc);
            drawText2D("BODY TO LIVE", 360.0f, 300.0f, 10.0f, VAO, modelLoc, colorLoc, typeLoc);

            glfwSwapBuffers(window);
            glfwPollEvents();
            continue;
        }

        // --- Collect keys by XZ proximity ---
        for (int i = 0; i < 5; i++) {
            if (!keysCollected[i]) {
                keyRotations[i] += 80.0f * deltaTime;

                float xzDist = glm::length(glm::vec2(
                    playerPos.x - keyPositions[i].x,
                    playerPos.z - keyPositions[i].z));
                if (xzDist < 2.5f) {
                    keysCollected[i] = true;
                }
            }
        }

        glClearColor(0.05f, 0.05f, 0.1f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glUseProgram(shaderProgram);

        // --- 3D CAMERA SETUP ---
        glm::mat4 view;
        if (isThirdPerson) {
            glm::vec3 camPos = playerPos - cameraFront * 8.0f + glm::vec3(0.0f, 5.0f, 0.0f);
            view = glm::lookAt(camPos, playerPos + glm::vec3(0.0f, 2.0f, 0.0f), cameraUp);
        }
        else {
            glm::vec3 headPos = playerPos + glm::vec3(0.0f, playerHeight, 0.0f);
            view = glm::lookAt(headPos, headPos + cameraFront, cameraUp);
        }
        glm::mat4 projection = glm::perspective(glm::radians(60.0f),
            (float)SCR_WIDTH / (float)SCR_HEIGHT, 0.1f, 300.0f);

        glUniformMatrix4fv(viewLoc, 1, GL_FALSE, glm::value_ptr(view));
        glUniformMatrix4fv(projLoc, 1, GL_FALSE, glm::value_ptr(projection));

        // 1. Floor
        glm::mat4 floorModel = glm::scale(
            glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -0.1f, 0.0f)),
            glm::vec3(120.0f, 0.2f, 120.0f));
        drawCube(VAO, modelLoc, colorLoc, typeLoc, floorModel, glm::vec3(1.0f), 2);

        // 2. Tent Walls
        float tentRadius = 60.0f;
        float wallHeight = 30.0f;
        float wallWidth = 50.0f;

        for (int i = 0; i < 8; ++i) {
            float angle = glm::radians(i * 45.0f);
            glm::mat4 wall = glm::mat4(1.0f);
            wall = glm::translate(wall, glm::vec3(tentRadius * sin(angle), wallHeight / 2.0f, tentRadius * cos(angle)));
            wall = glm::rotate(wall, angle, glm::vec3(0.0f, 1.0f, 0.0f));
            wall = glm::scale(wall, glm::vec3(wallWidth, wallHeight, 1.0f));
            drawCube(VAO, modelLoc, colorLoc, typeLoc, wall, glm::vec3(1.0f), 1);
        }

        // Flat Roof
        glm::mat4 roof = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, wallHeight, 0.0f));
        roof = glm::scale(roof, glm::vec3(125.0f, 0.5f, 125.0f));
        drawCube(VAO, modelLoc, colorLoc, typeLoc, roof, glm::vec3(1.0f), 1);

        // 3. Draw Scene Boxes
        for (const auto& box : sceneBoxes) {
            glm::mat4 model = glm::translate(glm::mat4(1.0f), box.center);
            model = glm::scale(model, box.size);
            drawCube(VAO, modelLoc, colorLoc, typeLoc, model, box.color, box.type);
        }

        // 4. EXIT DOOR
        bool allKeysCollected = true;
        for (int i = 0; i < 5; i++) {
            if (!keysCollected[i]) allKeysCollected = false;
        }

        if (allKeysCollected) {
            glm::mat4 doorModel = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 4.0f, -48.0f));
            doorModel = glm::scale(doorModel, glm::vec3(4.5f, 6.0f, 0.8f));
            drawCube(VAO, modelLoc, colorLoc, typeLoc, doorModel, glm::vec3(0.9f, 0.1f, 0.1f), 0);

            drawText3D("EXIT", glm::vec3(-1.6f, 6.0f, -47.55f), 0.2f, VAO, modelLoc, colorLoc, typeLoc);
            drawText3D("EXIT", glm::vec3(-1.6f, 6.0f, -48.45f), 0.2f, VAO, modelLoc, colorLoc, typeLoc);
        }

        // 5. Draw The Real Keys
        for (int i = 0; i < 5; i++) {
            if (!keysCollected[i]) {
                drawRealKey(VAO, modelLoc, colorLoc, typeLoc, keyRotations[i], keyPositions[i]);
            }
        }

        // 6. Photo Frames on Walls (UPDATED - uses all 9 textures)
        glActiveTexture(GL_TEXTURE0);
        drawPhotoFrames(VAO, modelLoc, colorLoc, typeLoc, frameTextures);

        // 7. Character Model (third-person)
        if (isThirdPerson) {
            glm::mat4 body = glm::mat4(1.0f);
            body = glm::translate(body, playerPos + glm::vec3(0.0f, playerHeight / 2.0f, 0.0f));
            body = glm::rotate(body, glm::radians(-yaw - 90.0f), glm::vec3(0.0f, 1.0f, 0.0f));

            glm::mat4 bodyRed = glm::scale(glm::translate(body, glm::vec3(-0.3f, 0.0f, 0.0f)), glm::vec3(0.6f, 2.0f, 0.7f));
            drawCube(VAO, modelLoc, colorLoc, typeLoc, bodyRed, glm::vec3(0.8f, 0.1f, 0.1f), 0);

            glm::mat4 bodyBlue = glm::scale(glm::translate(body, glm::vec3(0.3f, 0.0f, 0.0f)), glm::vec3(0.6f, 2.0f, 0.7f));
            drawCube(VAO, modelLoc, colorLoc, typeLoc, bodyBlue, glm::vec3(0.1f, 0.1f, 0.8f), 0);

            glm::mat4 head = glm::scale(glm::translate(body, glm::vec3(0.0f, 1.5f, 0.0f)), glm::vec3(1.0f, 1.0f, 1.0f));
            drawCube(VAO, modelLoc, colorLoc, typeLoc, head, glm::vec3(1.0f, 1.0f, 1.0f), 0);
        }

        // 8. HUD Rendering
        glClear(GL_DEPTH_BUFFER_BIT);

        glm::mat4 orthoProj = glm::ortho(0.0f, (float)SCR_WIDTH, 0.0f, (float)SCR_HEIGHT, -1.0f, 1.0f);
        glm::mat4 orthoView = glm::mat4(1.0f);
        glUniformMatrix4fv(projLoc, 1, GL_FALSE, glm::value_ptr(orthoProj));
        glUniformMatrix4fv(viewLoc, 1, GL_FALSE, glm::value_ptr(orthoView));

        glm::mat4 uiPanel = glm::scale(
            glm::translate(glm::mat4(1.0f), glm::vec3(160.0f, SCR_HEIGHT - 40.0f, 0.0f)),
            glm::vec3(280.0f, 50.0f, 1.0f));
        drawCube(VAO, modelLoc, colorLoc, typeLoc, uiPanel, glm::vec3(0.2f, 0.2f, 0.2f), 0);

        for (int i = 0; i < 5; i++) {
            glm::mat4 uiCount = glm::scale(
                glm::translate(glm::mat4(1.0f), glm::vec3(60.0f + i * 50.0f, SCR_HEIGHT - 40.0f, 0.01f)),
                glm::vec3(30.0f, 30.0f, 1.0f));
            drawCube(VAO, modelLoc, colorLoc, typeLoc, uiCount,
                keysCollected[i] ? glm::vec3(1.0f, 0.84f, 0.0f) : glm::vec3(0.1f, 0.1f, 0.1f), 0);
        }

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    // Cleanup
    glDeleteTextures(9, frameTextures);   // UPDATED: 9 textures
    glDeleteVertexArrays(1, &VAO);
    glDeleteBuffers(1, &VBO);
    glDeleteProgram(shaderProgram);
    glfwTerminate();
    return 0;
}

// ==========================================
// Native Text Rendering Helper Functions
// ==========================================
const char* getLetterBits(char c) {
    switch (c) {
    case 'A': return "010101111101101";
    case 'B': return "110101110101110";
    case 'D': return "110101101101110";
    case 'E': return "111100110100111";
    case 'H': return "101101111101101";
    case 'I': return "111010010010111";
    case 'L': return "100100100100111";
    case 'N': return "111101101101101";
    case 'O': return "111101101101111";
    case 'T': return "111010010010010";
    case 'U': return "101101101101111";
    case 'V': return "101101101101010";
    case 'W': return "101101101111101";
    case 'X': return "101101010101101";
    case 'Y': return "101101010010010";
    case ',': return "000000000010100";
    default:  return "000000000000000";
    }
}

void drawText2D(const std::string& text, float startX, float startY, float scale,
    unsigned int VAO, unsigned int modelLoc, unsigned int colorLoc, unsigned int typeLoc)
{
    float xOffset = 0.0f;
    glm::vec3 textColor(0.0f, 0.0f, 0.0f);
    for (char c : text) {
        const char* bits = getLetterBits(c);
        for (int row = 0; row < 5; row++) {
            for (int col = 0; col < 3; col++) {
                if (bits && bits[row * 3 + col] == '1') {
                    glm::mat4 m = glm::translate(glm::mat4(1.0f),
                        glm::vec3(startX + xOffset + col * scale, startY - row * scale, 0.0f));
                    m = glm::scale(m, glm::vec3(scale, scale, 1.0f));
                    drawCube(VAO, modelLoc, colorLoc, typeLoc, m, textColor, 0);
                }
            }
        }
        xOffset += scale * 4.0f;
    }
}

void drawText3D(const std::string& text, glm::vec3 startPos, float scale,
    unsigned int VAO, unsigned int modelLoc, unsigned int colorLoc, unsigned int typeLoc)
{
    float xOffset = 0.0f;
    glm::vec3 textColor(1.0f, 1.0f, 1.0f);
    for (char c : text) {
        const char* bits = getLetterBits(c);
        for (int row = 0; row < 5; row++) {
            for (int col = 0; col < 3; col++) {
                if (bits && bits[row * 3 + col] == '1') {
                    glm::mat4 m = glm::translate(glm::mat4(1.0f),
                        startPos + glm::vec3(xOffset + col * scale, -row * scale, 0.0f));
                    m = glm::scale(m, glm::vec3(scale, scale, scale));
                    drawCube(VAO, modelLoc, colorLoc, typeLoc, m, textColor, 0);
                }
            }
        }
        xOffset += scale * 4.0f;
    }
}

// ==========================================
// Helper Functions
// ==========================================
void drawCube(unsigned int VAO, unsigned int modelLoc, unsigned int colorLoc, unsigned int typeLoc,
    glm::mat4 model, glm::vec3 color, int objType)
{
    glUniformMatrix4fv(modelLoc, 1, GL_FALSE, glm::value_ptr(model));
    glUniform3f(colorLoc, color.x, color.y, color.z);
    glUniform1i(typeLoc, objType);
    glBindVertexArray(VAO);
    glDrawArrays(GL_TRIANGLES, 0, 36);
}

void drawRealKey(unsigned int VAO, unsigned int modelLoc, unsigned int colorLoc, unsigned int typeLoc,
    float rotation, glm::vec3 position)
{
    glm::vec3 goldColor = glm::vec3(1.0f, 0.80f, 0.0f);
    glm::vec3 darkGold = glm::vec3(0.8f, 0.60f, 0.0f);

    glm::mat4 base = glm::translate(glm::mat4(1.0f), position);
    base = glm::rotate(base, glm::radians(rotation), glm::vec3(0.0f, 1.0f, 0.0f));
    base = glm::rotate(base, glm::radians(20.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    base = glm::scale(base, glm::vec3(0.45f));

    glm::mat4 m = glm::scale(glm::translate(base, glm::vec3(0.0f, 0.7f, 0.0f)), glm::vec3(1.2f, 0.25f, 0.25f));
    drawCube(VAO, modelLoc, colorLoc, typeLoc, m, goldColor, 0);
    m = glm::scale(glm::translate(base, glm::vec3(0.0f, -0.7f, 0.0f)), glm::vec3(1.2f, 0.25f, 0.25f));
    drawCube(VAO, modelLoc, colorLoc, typeLoc, m, goldColor, 0);
    m = glm::scale(glm::translate(base, glm::vec3(-0.5f, 0.0f, 0.0f)), glm::vec3(0.25f, 1.15f, 0.25f));
    drawCube(VAO, modelLoc, colorLoc, typeLoc, m, goldColor, 0);
    m = glm::scale(glm::translate(base, glm::vec3(0.5f, 0.0f, 0.0f)), glm::vec3(0.25f, 1.15f, 0.25f));
    drawCube(VAO, modelLoc, colorLoc, typeLoc, m, goldColor, 0);

    m = glm::scale(glm::translate(base, glm::vec3(0.0f, 0.0f, 0.01f)), glm::vec3(0.55f, 0.9f, 0.1f));
    drawCube(VAO, modelLoc, colorLoc, typeLoc, m, glm::vec3(0.05f, 0.03f, 0.0f), 0);

    m = glm::scale(glm::translate(base, glm::vec3(0.0f, -1.8f, 0.0f)), glm::vec3(0.3f, 2.0f, 0.25f));
    drawCube(VAO, modelLoc, colorLoc, typeLoc, m, goldColor, 0);

    m = glm::scale(glm::translate(base, glm::vec3(0.4f, -2.4f, 0.0f)), glm::vec3(0.5f, 0.22f, 0.22f));
    drawCube(VAO, modelLoc, colorLoc, typeLoc, m, darkGold, 0);
    m = glm::scale(glm::translate(base, glm::vec3(0.35f, -1.9f, 0.0f)), glm::vec3(0.4f, 0.22f, 0.22f));
    drawCube(VAO, modelLoc, colorLoc, typeLoc, m, darkGold, 0);
    m = glm::scale(glm::translate(base, glm::vec3(0.3f, -1.4f, 0.0f)), glm::vec3(0.3f, 0.22f, 0.22f));
    drawCube(VAO, modelLoc, colorLoc, typeLoc, m, darkGold, 0);

    m = glm::scale(glm::translate(base, glm::vec3(0.0f, -2.85f, 0.0f)), glm::vec3(0.32f, 0.22f, 0.25f));
    drawCube(VAO, modelLoc, colorLoc, typeLoc, m, goldColor, 0);
}

// ==========================================
// UPDATED: drawPhotoFrames - both primary AND
// secondary frames now show real textures
// ==========================================
void drawPhotoFrames(unsigned int VAO, unsigned int modelLoc, unsigned int colorLoc,
    unsigned int typeLoc, unsigned int* frameTextures)
{
    float tentRadius = 58.5f;
    float wallHeight = 30.0f;

    // Wooden/decorative border colors for each wall
    glm::vec3 frameColors[] = {
        glm::vec3(0.55f, 0.27f, 0.07f),   // dark wood
        glm::vec3(0.8f,  0.6f,  0.2f),    // gold
        glm::vec3(0.3f,  0.15f, 0.05f),   // dark brown
        glm::vec3(0.6f,  0.4f,  0.8f),    // purple
        glm::vec3(0.2f,  0.5f,  0.8f),    // blue
        glm::vec3(0.8f,  0.2f,  0.2f),    // red
        glm::vec3(0.2f,  0.7f,  0.3f),    // green
        glm::vec3(0.9f,  0.9f,  0.1f),    // yellow
    };

    for (int i = 0; i < 8; ++i)
    {
        float angle = glm::radians(i * 45.0f);
        float wx = tentRadius * sin(angle);
        float wz = tentRadius * cos(angle);

        // -------------------------------------------------------
        // PRIMARY FRAME (large, center of wall) - uses frame[i]
        // -------------------------------------------------------
        {
            // Step 1: Draw thick colored border BEHIND the picture
            glm::mat4 border = glm::mat4(1.0f);
            border = glm::translate(border, glm::vec3(wx, wallHeight * 0.45f, wz));
            border = glm::rotate(border, angle, glm::vec3(0.0f, 1.0f, 0.0f));
            border = glm::scale(border, glm::vec3(6.6f, 5.1f, 0.25f)); // slightly bigger than picture
            drawCube(VAO, modelLoc, colorLoc, typeLoc, border, frameColors[i], 0);

            // Step 2: Draw the actual picture on top (slightly in front)
            glm::mat4 pic = glm::mat4(1.0f);
            pic = glm::translate(pic, glm::vec3(wx, wallHeight * 0.45f, wz));
            pic = glm::rotate(pic, angle, glm::vec3(0.0f, 1.0f, 0.0f));
            pic = glm::scale(pic, glm::vec3(6.0f, 4.5f, 0.35f));

            // Bind this wall's texture
            glBindTexture(GL_TEXTURE_2D, frameTextures[i]);
            drawCube(VAO, modelLoc, colorLoc, typeLoc, pic, glm::vec3(1.0f), 6); // type 6 = texture
        }

        // -------------------------------------------------------
        // SECONDARY FRAME (smaller, offset to the side)
        // uses frameTextures[8] (the extra 9th image) rotated
        // -------------------------------------------------------
        {
            float offsetX = cos(angle) * 9.0f;
            float offsetZ = -sin(angle) * 9.0f;

            // Border for secondary frame
            glm::mat4 border2 = glm::mat4(1.0f);
            border2 = glm::translate(border2, glm::vec3(wx + offsetX, wallHeight * 0.30f, wz + offsetZ));
            border2 = glm::rotate(border2, angle, glm::vec3(0.0f, 1.0f, 0.0f));
            border2 = glm::scale(border2, glm::vec3(5.1f, 4.1f, 0.25f));
            drawCube(VAO, modelLoc, colorLoc, typeLoc, border2, frameColors[(i + 3) % 8], 0);

            // Picture for secondary frame
            glm::mat4 pic2 = glm::mat4(1.0f);
            pic2 = glm::translate(pic2, glm::vec3(wx + offsetX, wallHeight * 0.30f, wz + offsetZ));
            pic2 = glm::rotate(pic2, angle, glm::vec3(0.0f, 1.0f, 0.0f));
            pic2 = glm::scale(pic2, glm::vec3(4.5f, 3.5f, 0.35f));

            // Secondary frames use a different texture each time (cycling through all 9)
            glBindTexture(GL_TEXTURE_2D, frameTextures[(i + 1) % 9]);
            drawCube(VAO, modelLoc, colorLoc, typeLoc, pic2, glm::vec3(1.0f), 6); // type 6 = texture
        }
    }

    glBindTexture(GL_TEXTURE_2D, 0); // unbind when done
}

void addHollowPipeX(float startX, float endX, float y, float z, glm::vec3 color) {
    float L = std::abs(endX - startX);
    float cx = (startX + endX) / 2.0f;
    float S = 6.0f;
    float t = 1.0f;

    glm::vec3 fPos(cx, y - S / 2.0f - t / 2.0f, z);
    glm::vec3 fSz(L, t, S + 2.0f * t);
    sceneBoxes.push_back({ fPos, fSz, color, fPos - fSz / 2.0f, fPos + fSz / 2.0f, 4 });

    glm::vec3 cPos(cx, y + S / 2.0f + t / 2.0f, z);
    glm::vec3 cSz(L, t, S + 2.0f * t);
    sceneBoxes.push_back({ cPos, cSz, color, cPos - cSz / 2.0f, cPos + cSz / 2.0f, 4 });

    glm::vec3 w1Pos(cx, y, z - S / 2.0f - t / 2.0f);
    glm::vec3 w1Sz(L, S, t);
    sceneBoxes.push_back({ w1Pos, w1Sz, color, w1Pos - w1Sz / 2.0f, w1Pos + w1Sz / 2.0f, 4 });

    glm::vec3 w2Pos(cx, y, z + S / 2.0f + t / 2.0f);
    glm::vec3 w2Sz(L, S, t);
    sceneBoxes.push_back({ w2Pos, w2Sz, color, w2Pos - w2Sz / 2.0f, w2Pos + w2Sz / 2.0f, 4 });
}

void addHollowPipeZ(float startZ, float endZ, float x, float y, glm::vec3 color) {
    float L = std::abs(endZ - startZ);
    float cz = (startZ + endZ) / 2.0f;
    float S = 6.0f;
    float t = 1.0f;

    glm::vec3 fPos(x, y - S / 2.0f - t / 2.0f, cz);
    glm::vec3 fSz(S + 2.0f * t, t, L);
    sceneBoxes.push_back({ fPos, fSz, color, fPos - fSz / 2.0f, fPos + fSz / 2.0f, 4 });

    glm::vec3 cPos(x, y + S / 2.0f + t / 2.0f, cz);
    glm::vec3 cSz(S + 2.0f * t, t, L);
    sceneBoxes.push_back({ cPos, cSz, color, cPos - cSz / 2.0f, cPos + cSz / 2.0f, 4 });

    glm::vec3 w1Pos(x - S / 2.0f - t / 2.0f, y, cz);
    glm::vec3 w1Sz(t, S, L);
    sceneBoxes.push_back({ w1Pos, w1Sz, color, w1Pos - w1Sz / 2.0f, w1Pos + w1Sz / 2.0f, 4 });

    glm::vec3 w2Pos(x + S / 2.0f + t / 2.0f, y, cz);
    glm::vec3 w2Sz(t, S, L);
    sceneBoxes.push_back({ w2Pos, w2Sz, color, w2Pos - w2Sz / 2.0f, w2Pos + w2Sz / 2.0f, 4 });
}

// ==========================================
// createSceneBoxes
// ==========================================
void createSceneBoxes()
{
    // ---- Table ----
    glm::vec3 tableTop(0.0f, 2.5f, 0.0f);
    glm::vec3 tableSz(6.0f, 0.3f, 4.0f);
    sceneBoxes.push_back({ tableTop, tableSz, glm::vec3(0.65f, 0.42f, 0.88f),
        tableTop - tableSz / 2.0f, tableTop + tableSz / 2.0f, 0 });

    glm::vec3 legPos[] = {
        glm::vec3(2.5f, 1.25f,  1.5f), glm::vec3(-2.5f, 1.25f,  1.5f),
        glm::vec3(2.5f, 1.25f, -1.5f), glm::vec3(-2.5f, 1.25f, -1.5f)
    };
    for (int i = 0; i < 4; i++) {
        glm::vec3 lPos = legPos[i];
        glm::vec3 lSz(0.4f, 2.5f, 0.4f);
        sceneBoxes.push_back({ lPos, lSz, glm::vec3(0.50f, 0.30f, 0.72f),
            lPos - lSz / 2.0f, lPos + lSz / 2.0f, 0 });
    }

    // ---- Box clusters ----
    glm::vec3 boxSize = glm::vec3(3.0f, 3.0f, 3.0f);
    glm::vec3 colors[] = {
        glm::vec3(0.92f, 0.52f, 0.72f),
        glm::vec3(0.45f, 0.88f, 0.72f),
        glm::vec3(0.68f, 0.48f, 0.92f)
    };

    glm::vec3 clusterCenters[] = {
        glm::vec3(15,  0,  15), glm::vec3(-20,  0,  10), glm::vec3(25, 0, -15),
        glm::vec3(-15,  0, -25), glm::vec3(5,  0,  30), glm::vec3(-30, 0,  -5),
        glm::vec3(35,  0,   0), glm::vec3(-5,  0, -35)
    };

    for (int i = 0; i < 8; i++) {
        glm::vec3 pos1 = clusterCenters[i] + glm::vec3(-1.6f, 1.5f, 0.0f);
        sceneBoxes.push_back({ pos1, boxSize, colors[i % 3],
            pos1 - boxSize / 2.0f, pos1 + boxSize / 2.0f });

        glm::vec3 pos2 = clusterCenters[i] + glm::vec3(1.6f, 1.5f, 0.5f);
        sceneBoxes.push_back({ pos2, boxSize, colors[(i + 1) % 3],
            pos2 - boxSize / 2.0f, pos2 + boxSize / 2.0f });

        glm::vec3 pos3 = clusterCenters[i] + glm::vec3(0.2f, 4.5f, 0.2f);
        sceneBoxes.push_back({ pos3, boxSize, colors[(i + 2) % 3],
            pos3 - boxSize / 2.0f, pos3 + boxSize / 2.0f });
    }
    glm::vec3 pos25 = glm::vec3(0.0f, 1.5f, -20.0f);
    sceneBoxes.push_back({ pos25, boxSize, colors[0],
        pos25 - boxSize / 2.0f, pos25 + boxSize / 2.0f });

    // ---- Extra boxes ----
    struct ExtraBox { glm::vec3 pos; glm::vec3 sz; glm::vec3 col; };
    ExtraBox extras[] = {
        { glm::vec3(-40.0f,  3.0f,  10.0f), glm::vec3(6,6,6), glm::vec3(0.92f, 0.45f, 0.55f) },
        { glm::vec3(40.0f,  3.0f, -10.0f),  glm::vec3(6,6,6), glm::vec3(0.42f, 0.62f, 0.95f) },
        { glm::vec3(0.0f,   3.0f,  40.0f),  glm::vec3(6,6,6), glm::vec3(0.38f, 0.88f, 0.58f) },
        { glm::vec3(0.0f,   3.0f, -42.0f),  glm::vec3(6,6,6), glm::vec3(0.95f, 0.85f, 0.28f) },
        { glm::vec3(-40.0f,  9.0f,  10.0f), glm::vec3(4,4,4), glm::vec3(0.95f, 0.65f, 0.28f) },
        { glm::vec3(40.0f,   9.0f, -10.0f), glm::vec3(4,4,4), glm::vec3(0.68f, 0.38f, 0.95f) },
        { glm::vec3(0.0f,    9.0f,  40.0f), glm::vec3(4,4,4), glm::vec3(0.22f, 0.85f, 0.82f) },
        { glm::vec3(-12.0f,  2.0f,  15.0f), glm::vec3(4,4,4), glm::vec3(0.88f, 0.42f, 0.85f) },
        { glm::vec3(18.0f,   2.0f, -30.0f), glm::vec3(4,4,4), glm::vec3(0.38f, 0.72f, 0.95f) },
        { glm::vec3(-35.0f,  2.0f, -20.0f), glm::vec3(4,4,4), glm::vec3(0.95f, 0.52f, 0.38f) },
        { glm::vec3(30.0f,   2.0f,  30.0f), glm::vec3(4,4,4), glm::vec3(0.28f, 0.90f, 0.48f) },
        { glm::vec3(-22.0f,  1.5f,  35.0f), glm::vec3(3,3,3), glm::vec3(0.95f, 0.88f, 0.32f) },
        { glm::vec3(45.0f,   1.5f,  20.0f), glm::vec3(3,3,3), glm::vec3(0.42f, 0.92f, 0.58f) },
        { glm::vec3(-45.0f,  1.5f, -15.0f), glm::vec3(3,3,3), glm::vec3(0.90f, 0.35f, 0.68f) },
        { glm::vec3(10.0f,   1.5f, -45.0f), glm::vec3(3,3,3), glm::vec3(0.32f, 0.58f, 0.95f) },
        { glm::vec3(28.0f,   1.5f,  28.0f), glm::vec3(4,3,4), glm::vec3(0.72f, 0.55f, 0.90f) },
        { glm::vec3(32.5f,   3.0f,  28.0f), glm::vec3(4,3,4), glm::vec3(0.62f, 0.45f, 0.82f) },
        { glm::vec3(37.0f,   4.5f,  28.0f), glm::vec3(4,3,4), glm::vec3(0.52f, 0.35f, 0.72f) },
        { glm::vec3(-10.0f,  4.0f, -10.0f), glm::vec3(8,1,8), glm::vec3(0.55f, 0.52f, 0.90f) },
        { glm::vec3(-20.0f,  6.0f, -10.0f), glm::vec3(6,1,6), glm::vec3(0.65f, 0.42f, 0.90f) },
        { glm::vec3(-28.0f,  8.0f, -10.0f), glm::vec3(5,1,5), glm::vec3(0.75f, 0.32f, 0.95f) },
        { glm::vec3(-38.0f,  3.0f,  35.0f), glm::vec3(5,6,5), glm::vec3(0.28f, 0.75f, 0.95f) },
        { glm::vec3(-38.0f,  9.0f,  35.0f), glm::vec3(4,6,4), glm::vec3(0.42f, 0.82f, 0.97f) },
        { glm::vec3(-38.0f, 15.0f,  35.0f), glm::vec3(3,6,3), glm::vec3(0.55f, 0.90f, 1.00f) },
    };

    int numExtras = sizeof(extras) / sizeof(ExtraBox);
    for (int i = 0; i < numExtras; i++) {
        glm::vec3 p = extras[i].pos;
        glm::vec3 s = extras[i].sz;
        glm::vec3 c = extras[i].col;
        sceneBoxes.push_back({ p, s, c, p - s / 2.0f, p + s / 2.0f });
    }

    // Exit stage platform
    glm::vec3 lastStagePos(0.0f, 0.5f, -48.0f);
    sceneBoxes.push_back({ lastStagePos, glm::vec3(5.0f, 1.0f, 5.0f), glm::vec3(0.22f, 0.18f, 0.32f),
        lastStagePos - glm::vec3(2.5f, 0.5f, 2.5f), lastStagePos + glm::vec3(2.5f, 0.5f, 2.5f), 0 });

    // ---- Step platforms ----
    glm::vec3 stepColor(0.88f, 0.58f, 0.82f);

    glm::vec3 s1(-10.0f, 1.0f, 45.0f);
    sceneBoxes.push_back({ s1, glm::vec3(5,2,5), stepColor, s1 - glm::vec3(2.5f,1,2.5f), s1 + glm::vec3(2.5f,1,2.5f), 0 });

    glm::vec3 s2(-15.0f, 4.2f, 45.0f);
    sceneBoxes.push_back({ s2, glm::vec3(4,0.5f,4), stepColor, s2 - glm::vec3(2,0.25f,2), s2 + glm::vec3(2,0.25f,2), 0 });

    glm::vec3 s3(-20.0f, 6.4f, 45.0f);
    sceneBoxes.push_back({ s3, glm::vec3(4,0.5f,4), stepColor, s3 - glm::vec3(2,0.25f,2), s3 + glm::vec3(2,0.25f,2), 0 });

    glm::vec3 s4(-25.0f, 8.5f, 45.0f);
    sceneBoxes.push_back({ s4, glm::vec3(6,1,6), stepColor, s4 - glm::vec3(3,0.5f,3), s4 + glm::vec3(3,0.5f,3), 0 });

    // ---- Spiral staircase ----
    for (int i = 1; i <= 45; i++) {
        glm::vec3 stPos(15.0f, i * 0.5f, 45.0f - i * 0.7f);
        sceneBoxes.push_back({ stPos, glm::vec3(5,0.5f,5), stepColor,
            stPos - glm::vec3(2.5f,0.25f,2.5f), stPos + glm::vec3(2.5f,0.25f,2.5f), 0 });
    }
    glm::vec3 yLanding(15.0f, 22.5f, 13.0f);
    sceneBoxes.push_back({ yLanding, glm::vec3(6,1,6), stepColor,
        yLanding - glm::vec3(3,0.5f,3), yLanding + glm::vec3(3,0.5f,3), 0 });

    // ---- Hollow pipes ----
    addHollowPipeZ(5.0f, 45.0f, -25.0f, 12.0f, glm::vec3(0.32f, 0.90f, 0.55f));
    addHollowPipeX(-40.0f, 10.0f, 18.0f, 20.0f, glm::vec3(0.68f, 0.38f, 0.95f));
    addHollowPipeZ(-30.0f, 10.0f, 15.0f, 26.0f, glm::vec3(0.95f, 0.90f, 0.32f));
}

// ==========================================
// Collision Detection
// ==========================================
bool checkXZCollision(glm::vec3 nextPos, float& suggestedY)
{
    float px = nextPos.x;
    float pz = nextPos.z;

    if (sqrt(px * px + pz * pz) > 58.0f) return true;

    for (const auto& box : sceneBoxes) {
        if (playerPos.y < box.maxBounds.y && playerPos.y + playerHeight > box.minBounds.y) {
            if (px > box.minBounds.x - 1.0f && px < box.maxBounds.x + 1.0f &&
                pz > box.minBounds.z - 1.0f && pz < box.maxBounds.z + 1.0f) {

                float stepDiff = box.maxBounds.y - playerPos.y;
                if (stepDiff > 0.0f && stepDiff <= 0.85f) {
                    if (box.maxBounds.y > suggestedY) {
                        suggestedY = box.maxBounds.y;
                    }
                    continue;
                }
                return true;
            }
        }
    }
    return false;
}

void processInput(GLFWwindow* window)
{
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);

    if (escapeSequence) return;

    if (glfwGetKey(window, GLFW_KEY_C) == GLFW_PRESS) {
        if (!cKeyPressed) {
            isThirdPerson = !isThirdPerson;
            cKeyPressed = true;
        }
    }
    if (glfwGetKey(window, GLFW_KEY_C) == GLFW_RELEASE) cKeyPressed = false;

    if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS && isGrounded) {
        playerVelocityY = jumpPower;
        isGrounded = false;
    }

    float speed = 20.0f * deltaTime;
    glm::vec3 nextPos = playerPos;
    glm::vec3 moveFront = glm::normalize(glm::vec3(cameraFront.x, 0.0f, cameraFront.z));
    glm::vec3 moveRight = glm::normalize(glm::cross(moveFront, cameraUp));

    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) nextPos += moveFront * speed;
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) nextPos -= moveFront * speed;
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) nextPos -= moveRight * speed;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) nextPos += moveRight * speed;

    float suggestedY = playerPos.y;
    if (!checkXZCollision(nextPos, suggestedY)) {
        playerPos.x = nextPos.x;
        playerPos.z = nextPos.z;
        if (suggestedY > playerPos.y && isGrounded) {
            playerPos.y = suggestedY;
        }
    }

    playerVelocityY += gravity * deltaTime;
    playerPos.y += playerVelocityY * deltaTime;

    bool landedOnBox = false;
    for (const auto& box : sceneBoxes) {
        bool overBox = (playerPos.x > box.minBounds.x - 0.8f && playerPos.x < box.maxBounds.x + 0.8f &&
            playerPos.z > box.minBounds.z - 0.8f && playerPos.z < box.maxBounds.z + 0.8f);

        if (overBox && playerVelocityY <= 0.0f) {
            float topSurface = box.maxBounds.y;
            if (playerPos.y <= topSurface + 0.1f && playerPos.y >= topSurface - 0.8f) {
                playerPos.y = topSurface;
                playerVelocityY = 0.0f;
                isGrounded = true;
                landedOnBox = true;
                break;
            }
        }
    }

    if (!landedOnBox) {
        if (playerPos.y <= 0.0f) {
            playerPos.y = 0.0f;
            playerVelocityY = 0.0f;
            isGrounded = true;
        }
    }

    bool allKeysCollected = true;
    for (int i = 0; i < 5; i++) {
        if (!keysCollected[i]) allKeysCollected = false;
    }

    if (allKeysCollected) {
        glm::vec3 doorPos(0.0f, 4.0f, -48.0f);
        if (glm::distance(playerPos, doorPos) < 5.0f) {
            if (glfwGetKey(window, GLFW_KEY_ENTER) == GLFW_PRESS) {
                escapeSequence = true;
            }
        }
    }
}

void mouse_callback(GLFWwindow* window, double xposIn, double yposIn)
{
    if (escapeSequence) return;

    float xpos = static_cast<float>(xposIn);
    float ypos = static_cast<float>(yposIn);
    if (firstMouse) { lastX = xpos; lastY = ypos; firstMouse = false; }
    float xoffset = xpos - lastX;
    float yoffset = lastY - ypos;
    lastX = xpos; lastY = ypos;
    float sensitivity = 0.1f;
    yaw += xoffset * sensitivity;
    pitch += yoffset * sensitivity;
    if (pitch > 89.0f)  pitch = 89.0f;
    if (pitch < -89.0f) pitch = -89.0f;
    glm::vec3 front;
    front.x = cos(glm::radians(yaw)) * cos(glm::radians(pitch));
    front.y = sin(glm::radians(pitch));
    front.z = sin(glm::radians(yaw)) * cos(glm::radians(pitch));
    cameraFront = glm::normalize(front);
}

void framebuffer_size_callback(GLFWwindow* window, int width, int height) {
    glViewport(0, 0, width, height);
}