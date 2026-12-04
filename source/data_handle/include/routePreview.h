#pragma once

#include <tuple>
#include <vector>

#include <GL/glew.h>
#include <glm/glm.hpp>
#include <render_object.h>

class RoutePreview : public RenderObject
{
private:
   	GLuint vertex_array_id[1];
    GLuint vertex_buffer[2];
	GLint position_attribute = -1;
	GLint color_attribute = -1;

    std::vector<GLfloat> location;
    std::vector<GLfloat> color;

    float offsetX;
    float offsetY;

    std::vector<std::tuple<int, int, float, float, float, std::int64_t>> routeData;
    float gradientScaler;
public:

    RoutePreview(std::vector<std::tuple<int, int, float, float, float, std::int64_t>> &routeData, float useGradientScaler);
    ~RoutePreview();

    void SetProjection(glm::mat4 p);

    float getOffsetX() const { return offsetX; }
    float getOffsetY() const { return offsetY; }

    virtual void UpdateModel(const glm::mat4& cam_view);
    virtual void Setup();
    virtual void Draw();
};


