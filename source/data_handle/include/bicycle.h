#pragma once

#include <GL/glew.h>
#include <glm/glm.hpp>
#include <render_object.h>

class Bicycle : public RenderObject
{
private:
	glm::vec4	*v4Vertices;
	glm::vec3	*v3Normal;
	glm::vec4	*v4AmbientDiffuseColor;
	
	unsigned int numberOfTriangles;

	GLuint vPosition;
	GLuint vAmbientDiffuseColor;
	GLuint vNormal;

	GLuint vao[1];
	GLuint vbo[3];

public:

	Bicycle(glm::vec4);
	~Bicycle();
	
	void SetNumberOfTriangles(unsigned int t);
	unsigned int GetNumberOfTriangles();
	void SetModelView(glm::mat4 mv);
	void SetProjection(glm::mat4 p);
	void UpdateModel(const glm::mat4& cam_view, glm::vec3& position, glm::vec3& position_next, float scale, bool flip);
	virtual void UpdateModel(const glm::mat4& cam_view);
	virtual void Setup();
	virtual void Draw();

}; 
