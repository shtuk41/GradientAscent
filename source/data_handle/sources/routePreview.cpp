#include <shaders.h>
#include <routePreview.h>
#include <utilities.h>

#define GLM_ENABLE_EXPERIMENTAL

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

struct RoadVertex
{
    glm::vec3 left;
    glm::vec3 right;
    RGBA color;
};

RoutePreview::RoutePreview(std::vector<route_point>& rt, float useGradientScaler, float xOffset, float yOffset, float averageElevation) :
                        routeData(rt),
                        gradientScaler(useGradientScaler),
                        offsetX(xOffset),
                        offsetY(yOffset),
                        averageElevation(averageElevation)
{
}

RoutePreview::~RoutePreview()
{
    glDeleteBuffers(2, vertex_buffer);
    glDeleteVertexArrays(1, vertex_array_id);
    glDisableVertexAttribArray(position_attribute);
    glDisableVertexAttribArray(color_attribute);
}

void RoutePreview::Setup()
{
#ifdef _WIN32
    program_id = LoadShaders(".\\shaders\\axisPlane.vert", ".\\shaders\\axisPlane.frag");
#elif defined(__linux__)
    program_id = LoadShaders("./shaders/axisPlane.vert", "./shaders/axisPlane.frag");
#endif

    const float trackWidth = 50.0f;
    const float halfWidth = trackWidth * 0.5f;
    const size_t n = routeData.size();

    if (n < 2)
        return;

    auto safeNormalize = [](const glm::vec2& v)
        {
            float len = glm::length(v);
            return (len < 1e-5f) ? glm::vec2(0.0f, 1.0f) : v / len;
        };

    auto getNormal = [&](size_t a, size_t b)
        {
            glm::vec2 dir(static_cast<float>(routeData[b].x - routeData[a].x),
                static_cast<float>(routeData[b].y - routeData[a].y));

            dir = safeNormalize(dir);
            return glm::vec2(-dir.y, dir.x);
        };

    struct RoadVertex
    {
        glm::vec3 left;
        glm::vec3 right;
        RGBA color;
    };

    std::vector<RoadVertex> roadVertices;
    roadVertices.reserve(n);

    for (size_t i = 0; i < n; ++i)
    {
        glm::vec2 normal;

        if (i == 0)
            normal = getNormal(0, 1);
        else if (i == n - 1)
            normal = getNormal(n - 2, n - 1);
        else
        {
            glm::vec2 n1 = getNormal(i - 1, i);
            glm::vec2 n2 = getNormal(i, i + 1);
            glm::vec2 sum = n1 + n2;

            normal = (glm::length(sum) < 1e-5f) ? n2 : safeNormalize(sum);
        }

        const auto& pt = routeData[i];

        glm::vec3 pos(static_cast<float>(pt.x) - offsetX,
            static_cast<float>(pt.y) - offsetY,
            static_cast<float>(pt.elevation) - averageElevation);

        roadVertices.push_back({
            pos + glm::vec3(normal * halfWidth, 0.0f),
            pos - glm::vec3(normal * halfWidth, 0.0f),
            gradientToColor(pt.gradient, gradientScaler)
            });
    }

    location.clear();
    color.clear();

    location.reserve((n - 1) * 18);
    color.reserve((n - 1) * 24);

    auto appendTriangle = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c,
        RGBA ca, RGBA cb, RGBA cc)
        {
            glm::vec3 normal = glm::cross(b - a, c - a);

            if (normal.z < 0.0f)
            {
                std::swap(b, c);
                std::swap(cb, cc);
            }

            auto appendVertex = [&](const glm::vec3& p, const RGBA& col)
                {
                    location.insert(location.end(), { p.x, p.y, p.z });
                    color.insert(color.end(), { col.r, col.g, col.b, col.a });
                };

            appendVertex(a, ca);
            appendVertex(b, cb);
            appendVertex(c, cc);
        };

    for (size_t i = 0; i < n - 1; ++i)
    {
        const auto& curr = roadVertices[i];
        const auto& next = roadVertices[i + 1];

        appendTriangle(curr.left, next.left, next.right,
            curr.color, next.color, next.color);

        appendTriangle(curr.left, next.right, curr.right,
            curr.color, next.color, curr.color);
    }

    glGenVertexArrays(1, vertex_array_id);
    glBindVertexArray(vertex_array_id[0]);

    glGenBuffers(2, vertex_buffer);

    glBindBuffer(GL_ARRAY_BUFFER, vertex_buffer[0]);
    glBufferData(GL_ARRAY_BUFFER, location.size() * sizeof(GLfloat),
        location.data(), GL_STATIC_DRAW);

    position_attribute = glGetAttribLocation(program_id, "vPosition");
    glVertexAttribPointer(position_attribute, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(position_attribute);

    glBindBuffer(GL_ARRAY_BUFFER, vertex_buffer[1]);
    glBufferData(GL_ARRAY_BUFFER, color.size() * sizeof(GLfloat),
        color.data(), GL_STATIC_DRAW);

    color_attribute = glGetAttribLocation(program_id, "vColor");
    glVertexAttribPointer(color_attribute, 4, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(color_attribute);

    model_view = glGetUniformLocation(program_id, "model_view");
    projection = glGetUniformLocation(program_id, "projection");

    model_matrix = glm::mat4(1.0f);
}

void RoutePreview::UpdateModel(const glm::mat4& cam_view)
{
    SetPosition(0, 0, 0);

    auto mm = glm::translate(model_matrix, glm::vec3(_X, _Y, _Z));

    model_view_matrix = cam_view * mm;
}

void RoutePreview::SetProjection(glm::mat4 p)
{
    projection_matrix = p;
}

void RoutePreview::Draw()
{
    glUniformMatrix4fv(model_view, 1, GL_FALSE, glm::value_ptr(model_view_matrix));
    glUniformMatrix4fv(projection, 1, GL_FALSE, glm::value_ptr(projection_matrix));

    glBindVertexArray(vertex_array_id[0]);
    glDrawArrays(GL_TRIANGLES, 0, location.size() / 3);
}
