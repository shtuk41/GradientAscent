#pragma once

#include <tuple>
#include <vector>

#include <GL/glew.h>
#include <glm/glm.hpp>
#include <render_object.h>
#include <route_container.h>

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
    float averageElevation;

    std::vector<route_point> routeData;
    float gradientScaler;
public:

    RoutePreview(std::vector<route_point> &routeData, float useGradientScaler, float xOffset, float yOffset, float averageElevation);
    ~RoutePreview();

    void SetProjection(glm::mat4 p);

    void setOffsetX(float offset) { offsetX = offset; }
    float getOffsetX() const { return offsetX; }
    void setOffsetY(float offset) { offsetY = offset; }
    float getOffsetY() const { return offsetY; }
    void setAverageElevation(float elevation) { averageElevation = elevation; }
    float getAverageElevation() const { return averageElevation; }

    virtual void UpdateModel(const glm::mat4& cam_view);
    virtual void Setup();
    virtual void Draw();
};


