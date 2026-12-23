// CTLab.cpp : This file contains the 'main' function. Program execution begins and ends there.
//

#include <exception>
#include <format>
#include <fstream>
#include <iostream>
#include <memory>
#include <utilities.h>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include <GL/glew.h>
#include <GLFW/glfw3.h>

#include <gdal.h>
#include "gdal_priv.h"
#include "cpl_conv.h"

#include <activity_stream.h>
#include <controls.h>
#include <geo_data_handler.h>
#include <mapPreview.h>
#include <routePreview.h>
#include <window.h>
#include <bicycle.h>
#include <route_container.h>

const float kCONTROL_WINDOW_SIZE = 400.0f;
const int kWINDOW_WIDTH = 1920;
const int kWINDOW_HEIGHT = 1080;


std::unique_ptr<Context> context;

static void glfw_error_callback(int error, const char* description)
{
	std::cout << "Glfw Error " << error << " : " << description << "\n";
}

int main()
{
	CPLSetConfigOption("PROJ_LIB", "C:\\vcpkg\\packages\\proj_x64-windows\\share\\proj");
	CPLSetConfigOption("GDAL_DATA", "C:\\vcpkg\\packages\\gdal_x64-windows\\share\\gdal");
	CPLSetConfigOption("OGR_INTERLEAVED_READING", "YES"); // Fixes the point accumulation limit
	GDALAllRegister();

	//fs::path testgpxpath(R"(D:\Files\GradientAscent\data\Afternoon_Ride.gpx)");
	//fs::path testgpxpath(R"(D:\Files\GradientAscent\data\Lunch_Ride.gpx)");
	//fs::path testgpxpath(R"(D:\Files\GradientAscent\data\Afternoon_Ride_09272026.gpx)");
	//fs::path testgpxpath(R"(D:\Files\GradientAscent\data\Victoria.gpx)");
	//fs::path testgpxpath(R"(D:\Files\GradientAscent\data\SaturdayRide.gpx)");
	//fs::path testgpxpath(R"(D:\Files\GradientAscent\data\Afternoon_Ride_Jordan.gpx)");
	//fs::path testgpxpath(R"(D:\Files\GradientAscent\data\Lunch_Ride_Alex.gpx)");
	//fs::path testosmpdfpath(R"(D:\Files\GradientAscent\data\north-america-latest.osm.pbf)");
	fs::path testosmpdfpath(R"(D:\Files\GradientAscent\data\minnesota-261022.osm.pbf)");
	//fs::path testgpxpath(R"(D:\Files\GradientAscent\data\Evening_Ride_1.gpx)");
	//fs::path testgpxpath(R"(D:\Files\GradientAscent\data\Afternoon_Ride_2.gpx)");


	std::map<std::string, fs::path> multi_route = { {std::string("ride1"), fs::path(R"(D:\Files\GradientAscent\data\Evening_Ride_1.gpx)")},
													{std::string("ride2"), fs::path(R"(D:\Files\GradientAscent\data\Afternoon_Ride_2.gpx)")}};
	//std::map<std::string, fs::path> multi_route = { {std::string("ride1"), fs::path(R"(D:\Files\GradientAscent\data\Evening_Ride_1.gpx)")},
	//												{std::string("ride2"), fs::path(R"(D:\Files\GradientAscent\data\Victoria.gpx)")}};

	if (multi_route.size() > 2)
	{
		std::cout << "Maximum number of routes is 2.  Exiting...";
		return 0;
	}

	route_container routes(multi_route);
	map_container mapContainer;

	float xOffset = 0.0f;
	float yOffset = 0.0f;

	try
	{
		std::cout << "Started loading osm.pdf file: " << testosmpdfpath.string() << std::endl;

		std::string tifElevationFilename = "common.tif";

		auto bc = routes.getBoundingCoordinates();

		if (!bc.has_value())
			throw std::runtime_error("looks like no valid routes found");

		const bounding_coordinates& boundingcoords = bc.value();

		bool elevationDataUpdated = ot_data_download(tifElevationFilename,
			boundingcoords.minlat,
			boundingcoords.maxlat,
			boundingcoords.minlon,
			boundingcoords.maxlon, 0.01f);

		fs::path geofilepath(tifElevationFilename);
		tiff_data_handler  tiffHandler(geofilepath);

		tiffHandler.getMiddleXY(xOffset, yOffset);

		os_data_handler osHandler(testosmpdfpath, boundingcoords.minlon, boundingcoords.minlat, boundingcoords.maxlon, boundingcoords.maxlat, elevationDataUpdated);
		
		size_t polygonsFilled = osHandler.fillMultipolygons(&tiffHandler, mapContainer);

		std::cout << std::format("Number of polygons filled for drawing: {}\n", polygonsFilled);

		routes.calculateTracks(&tiffHandler);
	}
	catch (std::exception& e)
	{
		std::cout << std::format("Global exception: {}", e.what());
		return 0;
	}

	routes.smoothGradient(21);

	float minimumGradient = routes.getMinRouteGradient();
	float maximumGradient = routes.getMaxRouteGradient();
	float averageElevation = routes.getAverageElevation();

	glfwSetErrorCallback(glfw_error_callback);

	if (!glfwInit())
		return -1;

	const char* glsl_version = "#version 330";
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);

	Window window(kWINDOW_WIDTH, 
					kWINDOW_HEIGHT, 
					Controls::key_callback, 
					Controls::mouse_callback, 
					Controls::mouse_button_callback, 
					Controls::scroll_callback,
					std::string(R"(..\..\..\graphics\icon\icon.png)"));

	std::cout << "Window Width: " << window.GetWidth() << '\n';
	std::cout << "Window Height: " << window.GetHeight() << '\n';

	context = std::make_unique<Context>(window.GetHandler());

	glfwSetInputMode(window.GetHandler(), GLFW_STICKY_KEYS, GL_FALSE);
	glfwSwapInterval(1); // Enable vsync

	glewExperimental = true;
	if (glewInit() != GLEW_OK)
	{
		std::cout << "Failed to initlize GLEW" << "\n";
		return 0;
	}

	Camera cameraGlobal(window.GetHandler(), 3.0);
	glm::vec3 current_pos = glm::vec3(0.0f, 0.0f, 1000.0f );
	cameraGlobal.setPosition(current_pos);

	Camera cameraBike1(window.GetHandler(), 3.0);
	Camera cameraBike2(window.GetHandler(), 3.0);

	Axes3d axes3d(1.2, 1.2, -1.2);
	axes3d.Setup();

	Bicycle bicycle1(glm::vec4(1.0f, 1.0f, 1.0f, 1.0f));
	bicycle1.Setup();

	Bicycle bicycle2(glm::vec4(1.0f, 0.0f, 1.0f, 1.0f));
	bicycle2.Setup();

	std::unique_ptr<RoutePreview> routePreview1 = std::make_unique<RoutePreview>(routes["ride1"], maximumGradient, xOffset, yOffset, averageElevation);
	routePreview1->Setup();

	std::unique_ptr<MapPreview> mapPreview1 = std::make_unique<MapPreview>(&mapContainer, xOffset, yOffset, averageElevation);
	mapPreview1->Setup();

	std::unique_ptr<RoutePreview> routePreview2 = std::make_unique<RoutePreview>(routes["ride2"], maximumGradient, xOffset, yOffset, averageElevation);
	routePreview2->Setup();

	std::unique_ptr<MapPreview> mapPreview = std::make_unique<MapPreview>(&mapContainer, xOffset, yOffset, averageElevation);
	mapPreview->Setup();

	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO const& io = ImGui::GetIO(); 
	ImGui::StyleColorsDark();
	ImGui_ImplGlfw_InitForOpenGL(window.GetHandler(), true);
	ImGui_ImplOpenGL3_Init(glsl_version);

	auto backgroundColor = ImVec4(23.0f/255.0f, 20.0f/255.0f, 20.0f/255.0f, 1.0f);

	float gradientScaleMax = maximumGradient;

	float animationSpeed = 0.1;
	int animationStart1 = false;
	float animationIndex1 = 0;
	int animationStart2 = false;
	float animationIndex2 = 0;
	int nextIndex = 15;

	while (!glfwWindowShouldClose(window.GetHandler()))
	{
		glfwPollEvents();

		ImGui_ImplOpenGL3_NewFrame();
		ImGui_ImplGlfw_NewFrame();
		ImGui::NewFrame();

		{
			static bool useGlobalCamera = true;
			const ImGuiViewport* viewport = ImGui::GetMainViewport();
			ImVec2 window_size(kCONTROL_WINDOW_SIZE, kWINDOW_HEIGHT);
			ImVec2 window_pos(viewport->WorkPos.x, viewport->WorkPos.y);
			ImVec2 pivot(0.0f, 0.0f);
			ImGui::SetNextWindowPos(window_pos, ImGuiCond_Always, pivot);
			ImGui::SetNextWindowSize(window_size, ImGuiCond_Always);
			ImGuiWindowFlags imguiflags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize;
			ImGui::Begin("Gradient Ascent", nullptr, imguiflags);

			ImGui::ColorEdit3("clear color", (float*)&backgroundColor);
			ImGui::Text("Application average %.3f ms/frame (%.1f FPS)", 1000.0f / ImGui::GetIO().Framerate, ImGui::GetIO().Framerate);
			ImGui::Separator();

			ImGui::Text("Minimum and maximum gradients %0.3f / %0.3f", minimumGradient, maximumGradient);
			ImGui::Separator();

			ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.85f);
			ImGui::SliderFloat("##Gradient Scale Max", &gradientScaleMax, 1.0f, 20.0f);
			ImGui::PopItemWidth();

			ImGui::SameLine();
			if (ImGui::Button("recalc"))
			{
				routePreview1 = std::make_unique<RoutePreview>(routes["ride1"], gradientScaleMax, xOffset, yOffset, averageElevation);
				routePreview1->Setup();
				routePreview2 = std::make_unique<RoutePreview>(routes["ride2"], gradientScaleMax, xOffset, yOffset, averageElevation);
				routePreview2->Setup();
			}
			ImGui::Separator();

			if (ImGui::Checkbox("Use global camera", &useGlobalCamera))
			{
				context->camType = useGlobalCamera ? CameraTypes::GLOBAL : CameraTypes::BIKE1;
			}
			ImGui::Separator();
			ImGui::TextUnformatted("Animation");
			ImGui::SameLine();

			const char* button_label = "Start";
			const ImGuiStyle& style = ImGui::GetStyle();
			const float button_width = ImGui::CalcTextSize(button_label).x + style.FramePadding.x * 2.0f + style.ItemSpacing.x;
			const float slider_width = (ImGui::GetContentRegionAvail().x - button_width) > 40.0f
				? (ImGui::GetContentRegionAvail().x - button_width)
				: 40.0f;

			ImGui::PushItemWidth(slider_width);
			ImGui::SliderFloat("##Animation", &animationSpeed, 0.1f, 10.0f);
			ImGui::PopItemWidth();

			ImGui::SameLine();
			if (ImGui::Button(button_label))
			{
				animationStart1 = true;
				animationStart2 = true;
			}
			ImGui::Separator();

			ImGui::Text("Next Index");
			ImGui::SameLine();
			ImGui::PushItemWidth(-1.0f); 
			ImGui::SliderInt("##Next Index", &nextIndex,10, 100);
			ImGui::PopItemWidth();

			ImGui::Separator();

			ImGui::End();
		}

		ImGui::Render();

		int display_w, display_h;
		glfwGetFramebufferSize(window.GetHandler(), &display_w, &display_h);
		glViewport(kCONTROL_WINDOW_SIZE, 0, display_w - kCONTROL_WINDOW_SIZE, display_h);
		glClearColor(backgroundColor.x * backgroundColor.w, backgroundColor.y * backgroundColor.w, backgroundColor.z * backgroundColor.w, backgroundColor.w);
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

		glEnable(GL_DEPTH_TEST);
		glEnable(GL_CULL_FACE);
		glCullFace(GL_BACK);
		glFrontFace(GL_CCW);


		//bike 1
		auto point1 = routes["ride1"][0];
		auto nextPoint1 = routes["ride1"][nextIndex];

		if (animationStart1)
		{
			animationIndex1 += animationSpeed;

			if (animationIndex1 >= float(routes["ride1"].size() - (nextIndex + 1)))
			{
				animationStart1 = false;
				animationIndex1 = 0;
			}

			point1 = routes["ride1"][floor(animationIndex1)];
			nextPoint1 = routes["ride1"][floor(animationIndex1 + nextIndex)];
		}

		float x_1, y_1, z_1, x1_1, y1_1, z1_1;

		x_1 = point1.x - routePreview1->getOffsetX();
		y_1 = point1.y - routePreview1->getOffsetY();
		z_1 = point1.elevation - routePreview1->getAverageElevation();

		x1_1 = nextPoint1.x - routePreview1->getOffsetX();
		y1_1 = nextPoint1.y - routePreview1->getOffsetY();
		z1_1 = nextPoint1.elevation - routePreview1->getAverageElevation();

		//bike 2
		auto point2 = routes["ride2"][0];
		auto nextPoint2 = routes["ride2"][nextIndex];

		float x_2, y_2, z_2, x1_2, y1_2, z1_2;

		if (animationStart2)
		{
			animationIndex2 += animationSpeed;

			if (animationIndex2 >= float(routes["ride2"].size() - (nextIndex + 1)))
			{
				animationStart2 = false;
				animationIndex2 = 0;
			}

			point2 = routes["ride2"][floor(animationIndex2)];
			nextPoint2 = routes["ride2"][floor(animationIndex2 + nextIndex)];
		}

		x_2 = point2.x - routePreview2->getOffsetX();
		y_2 = point2.y - routePreview2->getOffsetY();
		z_2 = point2.elevation - routePreview2->getAverageElevation();;

		x1_2 = nextPoint2.x - routePreview2->getOffsetX();
		y1_2 = nextPoint2.y - routePreview2->getOffsetY();
		z1_2 = nextPoint2.elevation - routePreview2->getAverageElevation();

		if (context->camType == CameraTypes::GLOBAL)
		{
			if (!ImGui::GetIO().WantCaptureMouse)
			{
				cameraGlobal.setOffsetX(context->latShift);
				cameraGlobal.setOffsetY(context->vertShift);

				if (Controls::moveback || Controls::key_w)
				{
					context->orthoLeft += 50;
					context->orthoRight -= 50;
					context->orthoBottom += 50;
					context->orthoTop -= 50;
				}
				else if (Controls::moveforward || Controls::key_s)
				{
					context->orthoLeft -= 50;
					context->orthoRight += 50;
					context->orthoBottom -= 50;
					context->orthoTop += 50;
				}

				cameraGlobal.computeViewProjectionMatrices(context->GetOrthoLeft(),
					context->GetOrthoRight(),
					context->GetOrthoBottom(),
					context->GetOrthoTop(),
					context->GetOrthoNear(),
					context->GetOrthoFar(),
					context->orientation);
			}
		}
		else if (context->camType == CameraTypes::BIKE1)
		{
			glm::vec p1 = glm::vec3(x_1, y_1, z_1 + 25);
			glm::vec pNext = glm::vec3(x1_1, y1_1, z1_1 + 15);

			cameraBike1.setPosition(p1);
			cameraBike1.computeViewProjectionMatrices(45.0f, 4.0f/3.0f, 0.1f, 1000.0f, p1, pNext);
		}
		else if (context->camType == CameraTypes::BIKE2)
		{
			glm::vec p1 = glm::vec3(x_2, y_2, z_2 + 25);
			glm::vec pNext = glm::vec3(x1_2, y1_2, z1_2 + 15);

			cameraBike2.setPosition(p1);
			cameraBike2.computeViewProjectionMatrices(45.0f, 4.0f / 3.0f, 0.0f, 1000.0f, p1, pNext);
		}
		else
		{
			std::cout << "No other camera is defined" << std::endl;
			return 0;
		}

		glm::mat4 projection_matrix;
		glm::mat4 view_matrix;

		if (context->camType == CameraTypes::GLOBAL)
		{
			projection_matrix = cameraGlobal.getProjectionMatrix();
			view_matrix = cameraGlobal.getViewMatrix();
		}
		else if (context->camType == CameraTypes::BIKE1)
		{
			projection_matrix = cameraBike1.getProjectionMatrix();
			view_matrix = cameraBike1.getViewMatrix();
		}
		else
		{
			std::cout << "No other camera is defined" << std::endl;
			return 0;
		}

		Controls::moveback = false;
		Controls::moveforward = false;
		Controls::key_w = false;
		Controls::key_s = false;

		glUseProgram(axes3d.GetProgramId());
		axes3d.UpdateModel(view_matrix);
		axes3d.SetProjection(projection_matrix);
		axes3d.Draw();

		glDisable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

		glUseProgram(mapPreview->GetProgramId());
		mapPreview->UpdateModel(view_matrix);
		mapPreview->SetProjection(projection_matrix);
		mapPreview->Draw();

		glUseProgram(routePreview1->GetProgramId());
		routePreview1->UpdateModel(view_matrix);
		routePreview1->SetProjection(projection_matrix);
		routePreview1->Draw();

		glUseProgram(routePreview2->GetProgramId());
		routePreview2->UpdateModel(view_matrix);
		routePreview2->SetProjection(projection_matrix);
		routePreview2->Draw();


		if (context->camType == CameraTypes::GLOBAL)
		{
			glm::vec3 bicycle1Pos(x_1, y_1, z_1 -100);
			glm::vec3 bicycle1PosNext(x1_1, y1_1, z1_1 -100);
			glUseProgram(bicycle1.GetProgramId());
			bicycle1.UpdateModel(view_matrix, bicycle1Pos, bicycle1PosNext, 0.3, true);
			bicycle1.SetProjection(projection_matrix);
		}
		else
		{
			glm::vec3 bicycle1Pos(x_1, y_1, z_1 + 8);
			glm::vec3 bicycle1PosNext(x1_1, y1_1, z1_1  + 8);
			glUseProgram(bicycle1.GetProgramId());
			bicycle1.UpdateModel(view_matrix, bicycle1Pos, bicycle1PosNext, 0.02, false);
			bicycle1.SetProjection(projection_matrix);
		}

		bicycle1.Draw();

		if (context->camType == CameraTypes::GLOBAL)
		{
			glm::vec3 bicycle2Pos(x_2, y_2, z_2 - 100);
			glm::vec3 bicycle2PosNext(x1_2, y1_2, z1_2 - 100);
			glUseProgram(bicycle2.GetProgramId());
			bicycle2.UpdateModel(view_matrix, bicycle2Pos, bicycle2PosNext, 0.3, true);
			bicycle2.SetProjection(projection_matrix);
		}
		else
		{
			glm::vec3 bicycle2Pos(x_2, y_2, z_2 + 8);
			glm::vec3 bicycle2PosNext(x1_2, y1_2, z1_2 + 8);
			glUseProgram(bicycle2.GetProgramId());
			bicycle2.UpdateModel(view_matrix, bicycle2Pos, bicycle2PosNext, 0.02, false);
			bicycle2.SetProjection(projection_matrix);
		}
		
		
		bicycle2.Draw();

		glViewport(0, 0, display_w, display_h);
		ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

		glfwSwapBuffers(window.GetHandler());
	}

	ImGui_ImplOpenGL3_Shutdown();
	ImGui_ImplGlfw_Shutdown();
	ImGui::DestroyContext();

	window.Destroy();
	window.~Window();

	glfwTerminate();

	return 0;

}
