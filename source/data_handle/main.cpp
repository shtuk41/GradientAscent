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
	fs::path testgpxpath(R"(D:\Files\GradientAscent\data\Lunch_Ride_Alex.gpx)");
	//fs::path testosmpdfpath(R"(D:\Files\GradientAscent\data\north-america-latest.osm.pbf)");
	fs::path testosmpdfpath(R"(D:\Files\GradientAscent\data\minnesota-261022.osm.pbf)");

	std::vector<std::tuple<int, int, float, float, float, std::int64_t>> routeData;

	map_container mapContainer;

	try
	{

		gpx track(testgpxpath);

		std::string trackName = testgpxpath.stem().string();;

		auto [minlat, maxlat, minlon, maxlon] = track.getMinMaxLatLon();
		std::cout << std::format("{}, {}, {}, {}\n", minlat, maxlat, minlon, maxlon);
		ot_data_download(trackName + ".tif", minlat, maxlat, minlon, maxlon, 0.01f);
		//warp_dem_to_utm(trackName + ".tif", trackName + "_5m.tif", 5.0);
		fs::path geofilepath(trackName + ".tif");
		tiff_data_handler tiffHandler(geofilepath);

		std::cout << "Started loading osm.pdf file: " << testosmpdfpath.string() << std::endl;
		os_data_handler osHandler(&tiffHandler, testosmpdfpath, minlon, minlat, maxlon, maxlat);

		size_t polygonsFilled = osHandler.fillMultipolygons(mapContainer);

		std::cout << std::format("Number of polygons filled for drawing: {}\n", polygonsFilled);

		auto trackpoints = track.getTrackpoints();
		std::cout << std::format("number of points: {}\n", trackpoints.size());

		routeData.reserve(trackpoints.size());

		trackpoint tp = trackpoints.front();

		float lastvalidElevation = std::numeric_limits<float>::quiet_NaN();;
		//int line = 0;
		//std::ofstream elevationFile("elevation.csv", std::ios::trunc);

		int row_last = -9999, col_last = -9999;

		auto centerLocation = track.getCenterLocation();
		float center_x, center_y;
		GEO_DATA_ERROR error = tiffHandler.getMetricCoordinates(centerLocation.first, centerLocation.second, center_x, center_y);

		if (error != GEO_DATA_ERROR::GEO_DATA_NO_ERROR)
			throw std::runtime_error("error while calculating metric coordinates for center location");

		for (auto& t : trackpoints)
		{
			//std::cout << std::format("Lat {}, Lon {}, Elevation {} at time {}\n", t.lat, t.lon, t.elevation, t.time);

			float elevation;
				
			GEO_DATA_ERROR error = tiffHandler.getElevation(t.lat, t.lon, elevation);

			if (error == GEO_DATA_ERROR::GEO_DATA_NO_ERROR)
			{
				lastvalidElevation = elevation;
			}
			else if (std::isnan(lastvalidElevation))
			{
				continue;
			}
			else
			{
				elevation = lastvalidElevation;
			}

			//std::string writeLine =  std::format("{},{},\n", line, elevation);
			//elevationFile.write(writeLine.c_str(), writeLine.length());
			//line += 1;

			//float difference = t.elevation - elevation;

			//std::cout << std::format("{}tiff elevation {}, difference is {} {}\n", GREEN, elevation, difference, RESET);
			tiffHandler.putTreckPoint(t.lat, t.lon);

			int row, col;

			GEO_DATA_ERROR pixelError = tiffHandler.getPixelCoordinate(t.lat, t.lon, row, col);

			bool samePoint = (row == row_last && col == col_last);


			if (pixelError == GEO_DATA_ERROR::GEO_DATA_NO_ERROR && !samePoint)
			{
				float gradient, distance;
				computeGradientDistance(tp, t, gradient, distance);
				float x, y;
				GEO_DATA_ERROR error = tiffHandler.getMetricCoordinates(t.lat, t.lon, x, y);

				if (error != GEO_DATA_ERROR::GEO_DATA_NO_ERROR)
					throw std::runtime_error(std::format("error while caclulating metric coordinates for {} {}", t.lat, t.lon));

				std::chrono::seconds sec_duration =
					std::chrono::duration_cast<std::chrono::seconds>(t.time.time_since_epoch());
				
				std::int64_t total_seconds = sec_duration.count();

				routeData.push_back({ int(x), -int(y), elevation * 10, gradient, distance, total_seconds});
			}

			tp = t;

			row_last = row;
			col_last = col;
		}

		std::cout << std::format("Saved points: {} vs reserved {}\n", routeData.size(), routeData.capacity());
	}
	catch (std::exception& e)
	{
		std::cout << std::format("Global exception: {}", e.what());
		return 0;
	}

	smoothGradient(routeData, 21);

	float minimumGradient = getMinRouteGradient(routeData);
	float maximumGradient = getMaxRouteGradient(routeData);

	glfwSetErrorCallback(glfw_error_callback);

	if (!glfwInit())
		return -1;

	const char* glsl_version = "#version 330";
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);

	int window_width = 1024;
	int window_height = 768;

	Window window(window_width, window_height, Controls::key_callback, Controls::mouse_callback, Controls::mouse_button_callback, Controls::scroll_callback);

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
	Camera routeCamera(window.GetHandler(), 3.0);

	glm::vec3 current_pos = glm::vec3(0.0f, 0.0f, 1000.0f );
	cameraGlobal.setPosition(current_pos);

	glm::vec3 current_route_pos = glm::vec3(11229.0f, -5805.0f, 3100.0f);
	routeCamera.setPosition(current_route_pos);

	glm::vec3 current_route_direction = glm::vec3(0.0f, 0.0f, 1.0f);
	routeCamera.setDirection(current_route_direction);

	Axes3d axes3d(1.2, 1.2, -1.2);
	axes3d.Setup();

	Bicycle bicycle;
	bicycle.Setup();

	std::unique_ptr<RoutePreview> routePreview = std::make_unique<RoutePreview>(routeData, maximumGradient);
	routePreview->Setup();

	std::unique_ptr<MapPreview> mapPreview = std::make_unique<MapPreview>(&mapContainer, &routeData);
	mapPreview->Setup();

	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO const& io = ImGui::GetIO(); (void)io;

	ImGui::StyleColorsDark();

	ImGui_ImplGlfw_InitForOpenGL(window.GetHandler(), true);
	ImGui_ImplOpenGL3_Init(glsl_version);

	auto backgroundColor = ImVec4(23.0f/255.0f, 20.0f/255.0f, 20.0f/255.0f, 1.0f);

	glDisable(GL_DEPTH_TEST);

	float gradientScaleMax = maximumGradient;

	int animationSpeed = 1;
	int animationStart = false;
	int animationIndex = 0;

	while (!glfwWindowShouldClose(window.GetHandler()))
	{
		glFrontFace(GL_CW);
		glfwPollEvents();

		ImGui_ImplOpenGL3_NewFrame();
		ImGui_ImplGlfw_NewFrame();
		ImGui::NewFrame();

		{
			static bool useGlobalCamera = true;
			ImGui::Begin("ControlWindow");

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
				routePreview = std::make_unique<RoutePreview>(routeData, gradientScaleMax);
				routePreview->Setup();
			}
			ImGui::Separator();

			if (ImGui::Checkbox("Use global camera", &useGlobalCamera))
			{
				context->camType = useGlobalCamera ? CameraTypes::GLOBAL : CameraTypes::ROUTE;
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
			ImGui::SliderInt("##Animation", &animationSpeed, 1, 100);
			ImGui::PopItemWidth();

			ImGui::SameLine();
			if (ImGui::Button(button_label))
			{
				animationStart = true;
			}
			ImGui::Separator();

			ImGui::End();
		}

		ImGui::Render();

		int display_w, display_h;
		glfwGetFramebufferSize(window.GetHandler(), &display_w, &display_h);
		glViewport(0, 0, display_w, display_h);
		glClearColor(backgroundColor.x * backgroundColor.w, backgroundColor.y * backgroundColor.w, backgroundColor.z * backgroundColor.w, backgroundColor.w);
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

		ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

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
		else
		{
			auto orient = glm::angleAxis(glm::radians(180.0f), glm::vec3(0.0f, 1.0f, 0.0f));

			routeCamera.computeViewProjectionMatrices(45.0f,
														4.0f/3.0f,
														-10000.0f, 
														10000.0f,
														//context->orientation
														orient);
		}

		glm::mat4 projection_matrix;
		glm::mat4 view_matrix;

		if (context->camType == CameraTypes::GLOBAL)
		{
			projection_matrix = cameraGlobal.getProjectionMatrix();
			view_matrix = cameraGlobal.getViewMatrix();
		}
		else
		{
			projection_matrix = routeCamera.getProjectionMatrix();
			view_matrix = routeCamera.getViewMatrix();
		}

		Controls::moveback = false;
		Controls::moveforward = false;
		Controls::key_w = false;
		Controls::key_s = false;

		glUseProgram(axes3d.GetProgramId());
		axes3d.UpdateModel(view_matrix);
		axes3d.SetProjection(projection_matrix);
		axes3d.Draw();

		//glDisable(GL_DEPTH_TEST); // optional: try disabling depth for translucent volume
		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		glDisable(GL_DEPTH_TEST);

		//glUseProgram(planeXY.GetProgramId());
		//planeXY.UpdateModel(view_matrix);
		//planeXY.SetProjection(projection_matrix);
		//planeXY.Draw();

		glUseProgram(routePreview->GetProgramId());
		routePreview->UpdateModel(view_matrix);
		routePreview->SetProjection(projection_matrix);
		routePreview->Draw();

		glUseProgram(mapPreview->GetProgramId());
		mapPreview->UpdateModel(view_matrix);
		mapPreview->SetProjection(projection_matrix);
		mapPreview->Draw();

		glUseProgram(bicycle.GetProgramId());

		auto point = routeData[0];
		auto nextPoint = routeData[10];
		float x, y, z, x1, y1, z1;

		if (animationStart)
		{
			animationIndex += animationSpeed;
						
			if (animationIndex >= routeData.size() - 11)
			{
				animationStart = false;
				animationIndex = 0;
			}

			point = routeData[animationIndex];
			nextPoint = routeData[animationIndex + 10];
		}

		x = std::get<0>(point) - routePreview->getOffsetX();
		y = -(std::get<1>(point) - routePreview->getOffsetY());
		z = -std::get<2>(point);

		x1 = std::get<0>(nextPoint) - routePreview->getOffsetX();
		y1 = -(std::get<1>(nextPoint) - routePreview->getOffsetY());
		z1 = -std::get<2>(nextPoint);

		glm::vec3 bicyclePos(x, y, z);
		glm::vec3 bicyclePosNext(x1,y1,z1);
		bicycle.UpdateModel(view_matrix, bicyclePos, bicyclePosNext);
		bicycle.SetProjection(projection_matrix);
		bicycle.Draw();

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
