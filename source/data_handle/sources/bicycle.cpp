#include <shaders.h>
#include <bicycle.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <optionsreader.h>
#include <cad_parser.h>

Bicycle::Bicycle(glm::vec4 color) : numberOfTriangles(0)
{
	//0.3f for map overview mode
	//0.02 for first perspective
	output_data d = CadParser::ParseToTriangleMesh(R"(D:\Files\GradientAscent\graphics\bicycle\bicycle.stl)", 
													numberOfTriangles, 
													0.3f);

	v4Vertices = d.output;
	v3Normal = d.normal;
	v4AmbientDiffuseColor = new glm::vec4[numberOfTriangles * 3];

	for (int nt = 0; nt < (int)GetNumberOfTriangles() * 3; nt++)
	{
		v4AmbientDiffuseColor[nt] = color;
	}
}

Bicycle::~Bicycle()
{
	delete[] v4Vertices;
	delete[] v4AmbientDiffuseColor;
}

void Bicycle::Setup()
{
	model_matrix = glm::mat4(1.0f);

	program_id = LoadShaders(".\\shaders\\bicycle.vert", ".\\shaders\\bicycle.frag");

	glGenVertexArrays(1, vao);
	glGenBuffers(3, vbo);

	// Setup whole triangle
	glBindVertexArray(vao[0]);

	glBindBuffer(GL_ARRAY_BUFFER, vbo[0]);
	glBufferData(GL_ARRAY_BUFFER, GetNumberOfTriangles() * 3 * sizeof(glm::vec4), v4Vertices, GL_STATIC_DRAW);
	vPosition = glGetAttribLocation(program_id, "vPosition");
	glEnableVertexAttribArray(vPosition);
	glVertexAttribPointer(vPosition, 4, GL_FLOAT, GL_FALSE, 0, 0);

	glBindBuffer(GL_ARRAY_BUFFER, vbo[1]);
	glBufferData(GL_ARRAY_BUFFER, GetNumberOfTriangles() * 3 * sizeof(glm::vec4), v4AmbientDiffuseColor, GL_STATIC_DRAW);
	vAmbientDiffuseColor = glGetAttribLocation(program_id, "vColor");
	glEnableVertexAttribArray(vAmbientDiffuseColor);
	glVertexAttribPointer(vAmbientDiffuseColor, 4, GL_FLOAT, GL_FALSE, 0, 0);

	glBindBuffer(GL_ARRAY_BUFFER, vbo[2]);
	glBufferData(GL_ARRAY_BUFFER, GetNumberOfTriangles() * 3 * sizeof(glm::vec3), v3Normal, GL_STATIC_DRAW);
	vNormal = glGetAttribLocation(program_id, "vNormal");
	glEnableVertexAttribArray(vNormal);
	glVertexAttribPointer(vNormal, 3, GL_FLOAT, GL_FALSE, 0, 0);

	model_view = glGetUniformLocation(program_id, "model_view");
	projection = glGetUniformLocation(program_id, "projection");
}

void Bicycle::SetNumberOfTriangles(unsigned int t) 
{ 
	numberOfTriangles = t; 
}

unsigned int Bicycle::GetNumberOfTriangles()
{
	return numberOfTriangles;
}

void Bicycle::SetModelView(glm::mat4 mv)
{
	model_view_matrix = mv;
}

void Bicycle::SetProjection(glm::mat4 p)
{
	projection_matrix = p;
}

void Bicycle::UpdateModel(const glm::mat4& cam_view, glm::vec3& position, glm::vec3& position_next)
{
	glm::vec3 direction = position_next - position;
	direction.z = 0.0f;

	float angle_rad = 0.0f;
	if (glm::length(direction) > 1e-6f)
	{
		angle_rad = std::atan2(direction.y, direction.x);
	}

	glm::mat4 translateMatrix = glm::translate(glm::mat4(1.0f), position);
	glm::mat4 rotateMatrix = glm::rotate(glm::mat4(1.0f), angle_rad, glm::vec3(0.0f, 0.0f, 1.0f));
	glm::mat4 modelMatrix = translateMatrix * rotateMatrix;
	glm::mat4 model_view_matrix = cam_view * modelMatrix;
	UpdateModel(model_view_matrix);
}

void Bicycle::UpdateModel(const glm::mat4& cam_view)
{
	//model_view_matrix = cam_view * model_matrix;
	SetPosition(0, 0, 0);

	auto mm = glm::translate(model_matrix, glm::vec3(_X, _Y, _Z));

	auto shvec = glm::vec3(0.0f, 0.0f, 1.0f);
	auto dir = glm::vec3(1.0f, 0.0f, 0.0f);
	//auto dir = glm::vec3(-0.08f, 0.025f, 0.99f);
	auto cross = glm::normalize(glm::cross(direction, shvec));
	float theta = glm::acos(glm::dot(direction, shvec));

	//mm = glm::rotate(mm, -theta, cross);
	mm = glm::rotate(mm, -theta, glm::vec3(1, 0, 0));
	model_view_matrix = cam_view * mm;
}

void Bicycle::Draw()
{
	glUniformMatrix4fv(model_view, 1, GL_FALSE, glm::value_ptr(model_view_matrix));
	glUniformMatrix4fv(projection, 1, GL_FALSE, glm::value_ptr(projection_matrix));

	glBindVertexArray(vao[0]);
	glDrawArrays(GL_TRIANGLES, 0, GetNumberOfTriangles() * 3);
}