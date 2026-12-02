#include <glm/glm.hpp>
#include <algorithm>
#include <optionsreader.h>
#include <cad_parser.h>
#include <stl_parser.h>

//#define OUTPUT_TO_FILE

std::string getFileExtension(std::string filepath)
{
	size_t dotLocation = filepath.rfind('.');

	if (dotLocation != std::string::npos) {

		auto extension = filepath.substr(dotLocation + 1);

		std::transform(extension.begin(),
			extension.end(),
			extension.begin(),
						[](unsigned char c) { return std::tolower(c); });

		return extension;

	}
	else {
		return "";
	}
}


output_data CadParser::ParseToTriangleMesh(const char *fileName, unsigned int &number_of_triangles, float size_coef = 1.0)
{
	float xoffset = 0.0f;
	float yoffset = 0.0f;
	float zoffset = 0.0f;

	std::ifstream stlFile;

#ifdef OUTPUT_TO_FILE
	std::ofstream dataFile;
#endif

	output_data data;
	data.output = 0;
	data.normal = 0;
	number_of_triangles = 0;
	unsigned int numberTriangles;

	std::vector<triangle> triangles;

	std::string extension = getFileExtension(std::string(fileName));

	//stl or stp?
	if (extension.compare("stl") == 0)
	{
		//stl
		triangles = StlParser::ParseToTriangles(fileName, numberTriangles);
		number_of_triangles = numberTriangles;
	}
	//else if (extension.compare("stp") == 0)
	//{
		//stp
	//	triangles = StpParser::ParseToTriangles(fileName, numberTriangles, options_reader::OptionsReader::GetModelsOptions()->GetStpLinearDeflection());
	//	number_of_triangles = numberTriangles;
	//}
	else
	{
		return data;
	}

#ifdef OUTPUT_TO_FILE
	dataFile << "Number of Triangles:	" << numberTriangles << std::endl;
#endif

	data.output = new glm::vec4[numberTriangles * 3];
	data.normal = new glm::vec3[numberTriangles * 3];
	number_of_triangles = numberTriangles;

	for (unsigned int ii = 0; ii < numberTriangles; ii++)
	{
		unsigned int index = ii * 3;
		triangle next = triangles[ii];

#ifdef OUTPUT_TO_FILE
			//dataFile << ii + 1;
			dataFile << next.norm.data[0] << ',' << next.norm.data[1] << ',' << next.norm.data[2] << ',';
#endif

			data.normal[index] =
				data.normal[index + 1] =
				data.normal[index + 2] = glm::vec3(next.norm.data[0], next.norm.data[1], next.norm.data[2]);

#ifdef OUTPUT_TO_FILE
			dataFile << next.points[0].data[0] << ',' << next.points[0].data[1] << ',' << next.points[0].data[2] << ',';
#endif	

		glm::vec3 tri1 = glm::vec3(next.points[0].data[0] * size_coef, next.points[0].data[1] * size_coef, next.points[0].data[2] * size_coef);
		data.output[index] = glm::vec4(tri1.x + xoffset, tri1.y + yoffset, tri1.z + zoffset, 1.0f);

#ifdef OUTPUT_TO_FILE
			dataFile << next.points[1].data[0] << ',' << next.points[1].data[1] << ',' << next.points[1].data[2] << ',';
#endif		
		glm::vec3 tri2 = glm::vec3(next.points[1].data[0] * size_coef, next.points[1].data[1] * size_coef, next.points[1].data[2] * size_coef);
		data.output[index + 1] = glm::vec4(tri2.x + xoffset, tri2.y + yoffset, tri2.z + zoffset, 1.0f);

#ifdef OUTPUT_TO_FILE
			dataFile << next.points[2].data[0] << ',' << next.points[2].data[1] << ',' << next.points[2].data[2] << ",\n";
#endif
		glm::vec3 tri3 = glm::vec3(next.points[2].data[0] * size_coef, next.points[2].data[1] * size_coef, next.points[2].data[2] * size_coef);
		data.output[index + 2] = glm::vec4(tri3.x + xoffset, tri3.y + yoffset, tri3.z + zoffset, 1.0f);
	}

	return data;
}