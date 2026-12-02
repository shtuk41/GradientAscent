#pragma once

#include <fstream>
#include <glm/glm.hpp>
#include <cad_common.h>


class CadParser
{
public:
	static output_data ParseToTriangleMesh(const char *FileName, unsigned int &number_of_triangles, float size_coef);
};