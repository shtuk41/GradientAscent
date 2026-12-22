
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/quaternion.hpp>
#include <camera.h>

Camera::Camera(GLFWwindow* w, float speed) : speed(speed), window(w)
{
	g_position = glm::vec3(0, 0, 1000.0f);
	g_initial_fov = glm::pi<float>() * 0.15f;
	g_direction = glm::vec3(0.0f, 0.0f, -1.0f);
	up = glm::vec3(0, 1, 0);
}

void Camera::setOffsetX(const float& offset)
{
	g_position_offset_x = glm::vec3(offset, 0.0f, 0.0f);
}

void Camera::setOffsetY(const float& offset)
{
	g_position_offset_y = glm::vec3(0.0f, offset, 0.0f);
}

void Camera::computeViewProjectionMatrices(float orthoLeft, float orthoRight, float orthoBottom, float orthoTop, float orthoNear, float orthoFar, glm::quat& orientation)
{
	float radius = 5000.0f; 
	glm::vec3 target = glm::vec3(0.0f, 0.0f, 0.0f);

	g_position = orientation * glm::vec3(0.0f, 0.0f, radius);

	glm::mat4 rotMat = glm::mat4_cast(orientation);
	glm::vec3 up = glm::vec3(rotMat * glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));

	g_projection_matrix = glm::ortho(orthoLeft, orthoRight, orthoBottom, orthoTop, orthoNear, orthoFar);
	g_view_matrix = glm::lookAt(g_position, target, up);
}

void Camera::computeViewProjectionMatrices(float fovDegrees, float aspectRatio, float nearPlane, float farPlane, const glm::vec3& position, const glm::vec3& target)
{
	g_position = position;
	//auto g_target = target;

	//g_position.z += 25;
	//g_target.z += 10;

	g_direction = target - g_position;
	glm::vec3 up = glm::vec3(0.0f, 0.0f, 1.0f);

	g_projection_matrix = glm::perspective(glm::radians(fovDegrees), aspectRatio, nearPlane, farPlane);
	g_view_matrix = glm::lookAt(g_position, target, up);
}



