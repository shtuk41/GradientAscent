// CTLab.cpp : This file contains the 'main' function. Program execution begins and ends there.
//

#include <chrono>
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
#include <bicycle.h>
#include <bleBridge.h>
#include <controls.h>
#include <geo_data_handler.h>
#include <mapPreview.h>
#include <route_container.h>
#include <routePreview.h>
#include <window.h>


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
	BleBridge bleBridge(true);
	bleBridge.Connect("");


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


	///std::map<std::string, fs::path> multi_route = { {std::string("ride1"), fs::path(R"(D:\Files\GradientAscent\data\Evening_Ride_1.gpx)")},
	//												{std::string("ride2"), fs::path(R"(D:\Files\GradientAscent\data\Afternoon_Ride_2.gpx)")}};
	//std::map<std::string, fs::path> multi_route = { {std::string("ride1"), fs::path(R"(D:\Files\GradientAscent\data\Evening_Ride_1.gpx)")},
	//												{std::string("ride2"), fs::path(R"(D:\Files\GradientAscent\data\Victoria.gpx)")}};
	//std::map<std::string, fs::path> multi_route = { { std::string("ride1"), fs::path(R"(D:\Files\GradientAscent\data\Afternoon_Walk_12242026.gpx)") } };
	//std::map<std::string, fs::path> multi_route = { { std::string("ride1"), fs::path(R"(D:\Files\GradientAscent\data\Afternoon_Walk_12262026.gpx)") } };
	std::map<std::string, fs::path> multi_route = { { std::string("ride1"), fs::path(R"(D:\Files\GradientAscent\data\Victoria.gpx)") } };

	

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

	std::vector<Camera> cameraBike;
	for (int ii = 0; ii < multi_route.size(); ii++)
	{
		cameraBike.push_back(Camera(window.GetHandler(), 3.0));
	}

	Axes3d axes3d(1.2, 1.2, -1.2);
	axes3d.Setup();

	std::vector<Bicycle> bicycle;
	bicycle.reserve(multi_route.size()); 

	for (int ii = 0; ii < multi_route.size(); ii++)
	{
		bicycle.emplace_back(ii == 0 ? glm::vec4(1.0f, 1.0f, 1.0f, 1.0f) : glm::vec4(1.0f, 0.0f, 1.0f, 1.0f));
		bicycle.back().Setup();
	}

	std::vector<std::unique_ptr<RoutePreview>> routePreview;

	for (int ii = 0; ii < multi_route.size(); ii++)
	{
		auto route = std::make_unique<RoutePreview>(routes[ii == 0 ? "ride1" : "ride2"], maximumGradient, xOffset, yOffset, averageElevation);
		route->Setup();
		routePreview.push_back(std::move(route));
	}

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

	int animationStart[2] = { true };
	float animationIndex[2] = { 0 };
	int nextIndex = 15;
	float total_distance_progress_calculated[2] = { 0.0f };

	auto lastTime = std::chrono::steady_clock::now();

	float totalRunningTimeSeconds = 0.0f;
	int totalSeconds = static_cast<int>(totalRunningTimeSeconds);
	int hours = totalSeconds / 3600;
	int minutes = (totalSeconds % 3600) / 60;
	int seconds = totalSeconds % 60;


	while (!glfwWindowShouldClose(window.GetHandler()))
	{
		float total_distance_miles[2] = { total_distance_progress_calculated[0] * 0.000621371f,
										total_distance_progress_calculated[1] * 0.000621371f };

		//calculate dt
		auto now = std::chrono::steady_clock::now();
		double dt = std::chrono::duration<double>(now - lastTime).count(); 
		if (dt > 0.1)
		{
			dt = 0.1;
		}

		lastTime = now;

		if (animationStart[0] && bleBridge.GetSpeedKmh() > 0.0f)
		{
			totalRunningTimeSeconds += dt;
			totalSeconds = static_cast<int>(totalRunningTimeSeconds);
			hours = totalSeconds / 3600;
			minutes = (totalSeconds % 3600) / 60;
			seconds = totalSeconds % 60;
		}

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
			}
			ImGui::Separator();

			if (ImGui::Checkbox("Use global camera", &useGlobalCamera))
			{
				context->camType = useGlobalCamera ? CameraTypes::GLOBAL : CameraTypes::BIKE1;
			}
			ImGui::Separator();
			ImGui::TextUnformatted("Animation");

			ImGui::Separator();

			ImGui::Text("Next Index");
			ImGui::SameLine();
			ImGui::PushItemWidth(-1.0f); 
			ImGui::SliderInt("##Next Index", &nextIndex,10, 100);
			ImGui::PopItemWidth();

			ImGui::Separator();

			ImGui::Text("Speed Kmh:");   ImGui::SameLine(130.0f); ImGui::Text("%.2f", bleBridge.GetSpeedKmh());
			ImGui::Text("Power Watt:");  ImGui::SameLine(130.0f); ImGui::Text("%.2f", bleBridge.GetPowerWatt());
			ImGui::Text("Cadence Rpm:"); ImGui::SameLine(130.0f); ImGui::Text("%.2f", bleBridge.GetCadenceRpm());

			ImGui::Separator();

			if (bleBridge.IsSimulationModeSet())
			{
				static float simSpeed = 0.0f; 

				ImGui::Text("Sim Speed:");
				ImGui::SameLine();
				ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
				if (ImGui::SliderFloat("##SimSpeed", &simSpeed, 0.0f, 200.0f, "%.1f mph"))
				{
					bleBridge.SetSimulatedSpeed(simSpeed * 1.60934);
				}
			}

			ImGui::Separator();

			ImGui::Text("Distance:"); 
			ImGui::SameLine(130.0f); 
			ImGui::Text("%.2f m / %0.2f miles", 
						total_distance_progress_calculated[0], 
						total_distance_miles[0]);

			ImGui::Separator();

			ImGui::Text("Time:"); 
			ImGui::SameLine(130.0f); 
			ImGui::Text("%02d:%02d:%02d", hours, minutes, seconds);

			ImGui::Separator();

			if (ImGui::Button("Restart"))
			{
				for (int ii = 0; ii < multi_route.size(); ii++)
				{
					animationStart[ii] = true;
					animationIndex[ii] = 0;
					total_distance_progress_calculated[ii] = 0.0f;
				}

				totalRunningTimeSeconds = 0.0f;
			}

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

		float x[2], y[2], z[2], x1[2], y1[2], z1[2];

		for (int ii = 0; ii < multi_route.size(); ii++)
		{
			const auto& route = routes[ii == 0 ? "ride1" : "ride2"];

			size_t idx = static_cast<size_t>(floor(animationIndex[ii]));

			auto pointCurrent = route[idx];
			auto directionPoint = route[idx + nextIndex];

			if (animationStart[ii])
			{
				total_distance_progress_calculated[ii] += (bleBridge.GetSpeedKmh() / 3.6) * dt;

				while (animationIndex[ii] + 1 < route.size() && routes[ii == 0 ? "ride1" : "ride2"][animationIndex[ii] + 1].total_distance <= total_distance_progress_calculated[ii])
				{
					animationIndex[ii]++;
				}

				if (animationIndex[ii] >= float(route.size() - (nextIndex + 1)))
				{
					animationStart[ii] = false;
					animationIndex[ii] = 0;
					total_distance_progress_calculated[ii] = 0.0f;
				}

				idx = static_cast<size_t>(floor(animationIndex[ii]));
				pointCurrent = route[idx];
				directionPoint = route[idx + nextIndex];

				if (idx + 1 < route.size())
				{
					const auto& forward_point = route[idx + 1];

					float start = pointCurrent.total_distance;
					float end = forward_point.total_distance;
					float length = end - start;

					float ratio = length > 0.0f ? (total_distance_progress_calculated[ii] - start) / length : 0.0f;

					pointCurrent.x += (forward_point.x - pointCurrent.x) * ratio;
					pointCurrent.y += (forward_point.y - pointCurrent.y) * ratio;
					pointCurrent.elevation += (forward_point.elevation - pointCurrent.elevation) * ratio;

					if (idx + nextIndex + 1 < route.size())
					{
						const auto& dirA = route[idx + nextIndex];
						const auto& dirB = route[idx + nextIndex + 1];

						directionPoint.x = dirA.x + (dirB.x - dirA.x) * ratio;
						directionPoint.y = dirA.y + (dirB.y - dirA.y) * ratio;
						directionPoint.elevation = dirA.elevation + (dirB.elevation - dirA.elevation) * ratio;
					}
				}
			}

			x[ii] = pointCurrent.x - routePreview[ii]->getOffsetX();
			y[ii] = pointCurrent.y - routePreview[ii]->getOffsetY();
			z[ii] = pointCurrent.elevation - routePreview[ii]->getAverageElevation();

			x1[ii] = directionPoint.x - routePreview[ii]->getOffsetX();
			y1[ii] = directionPoint.y - routePreview[ii]->getOffsetY();
			z1[ii] = directionPoint.elevation - routePreview[ii]->getAverageElevation();
		}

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
			glm::vec3 p1 = glm::vec3(x[0], y[0], z[0] + 25);
			glm::vec3 pNext = glm::vec3(x1[0], y1[0], z1[0] + 15);

			cameraBike[0].setPosition(p1);
			cameraBike[0].computeViewProjectionMatrices(45.0f, 4.0f / 3.0f, 0.1f, 1000.0f, p1, pNext);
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
			projection_matrix = cameraBike[0].getProjectionMatrix();
			view_matrix = cameraBike[0].getViewMatrix();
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

		for (int ii = 0; ii < multi_route.size(); ii++)
		{
			glUseProgram(routePreview[ii]->GetProgramId());
			routePreview[ii]->UpdateModel(view_matrix);
			routePreview[ii]->SetProjection(projection_matrix);
			routePreview[ii]->Draw();
		}

		if (context->camType == CameraTypes::GLOBAL)
		{
			for (int ii = 0; ii < multi_route.size(); ii++)
			{
				glm::vec3 bicyclePos(x[ii], y[ii], z[ii] - 100);
				glm::vec3 bicyclePosNext(x1[ii], y1[ii], z1[ii] - 100);
				glUseProgram(bicycle[ii].GetProgramId());
				bicycle[ii].UpdateModel(view_matrix, bicyclePos, bicyclePosNext, 0.3, true);
				bicycle[ii].SetProjection(projection_matrix);
			}
		}
		else
		{
			for (int ii = 0; ii < multi_route.size(); ii++)
			{
				glm::vec3 bicyclePos(x[ii], y[ii], z[ii] + 8);
				glm::vec3 bicyclePosNext(x1[ii], y1[ii], z1[ii] + 8);
				glUseProgram(bicycle[ii].GetProgramId());
				bicycle[ii].UpdateModel(view_matrix, bicyclePos, bicyclePosNext, 0.02, false);
				bicycle[ii].SetProjection(projection_matrix);
			}
		}

		for (int ii = 0; ii < multi_route.size(); ii++)
		{
			bicycle[ii].Draw();
		}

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
