#pragma once

#include <algorithm>
#include <format>
#include <iostream>
#include <map>
#include <numeric>
#include <optional>
#include <ranges>
#include <string>

#include <activity_stream.h>
#include <common_defs.h>
#include <geo_data_handler.h>


struct route_point
{
	int x = 0;
	int y = 0;
	float elevation = 0;
	float total_elevation = 0;
	float gradient = 0;
	float distance = 0;
	float total_distance = 0;
	std::int64_t total_seconds = 0;
};

struct bounding_coordinates
{
	float minlat;
	float maxlat;
	float minlon;
	float maxlon;

	bounding_coordinates() : minlat(0.0f), maxlat(0.0f), minlon(0.0f), maxlon(0.0f) {}

	bounding_coordinates(float minlat, float maxlat, float minlon, float maxlon)
		: minlat(minlat), maxlat(maxlat), minlon(minlon), maxlon(maxlon) {}
};

class route_container
{
private:
	std::map<std::string, fs::path> routesPaths;
	std::map<std::string, gpx> routeTracks;
	std::map<std::string, bounding_coordinates> boundingCoordinates;
	std::map<std::string, std::vector<route_point>> routeDataList;

public:
	route_container(std::map<std::string, fs::path>& routesPaths) : routesPaths(routesPaths)
	{
		for (auto& r : routesPaths)
		{
			routeTracks[r.first] = gpx(r.second);
		}

		for (auto& rt : routeTracks)
		{
			auto [minlat, maxlat, minlon, maxlon] = rt.second.getMinMaxLatLon();
			std::cout << std::format("{}, {}, {}, {}\n", minlat, maxlat, minlon, maxlon);
			boundingCoordinates[rt.first] = bounding_coordinates(minlat, maxlat, minlon, maxlon);
		}
	}

	std::optional<bounding_coordinates> getBoundingCoordinates()
	{
		if (boundingCoordinates.empty())
		{
			return std::nullopt;
		}

		auto it = boundingCoordinates.begin();
		bounding_coordinates bounds = it->second;
		++it;

		for (; it != boundingCoordinates.end(); ++it)
		{
			const bounding_coordinates& box = it->second;
			bounds.minlat = (std::min)(bounds.minlat, box.minlat);
			bounds.maxlat = (std::max)(bounds.maxlat, box.maxlat);
			bounds.minlon = (std::min)(bounds.minlon, box.minlon);
			bounds.maxlon = (std::max)(bounds.maxlon, box.maxlon);
		}

		std::cout << "Final bounds: " << bounds.minlat << "," << bounds.maxlat << "," << bounds.minlon << "," << bounds.maxlon << std::endl;

		return bounds;
	}

	void calculateTracks(tiff_data_handler * tiffHandler)
	{
		for (auto& kvpair : routeTracks)
		{
			auto track = kvpair.second;
			auto trackpoints = track.getTrackpoints();
			std::cout << std::format("number of points: {}\n", trackpoints.size());

			std::vector<route_point> routeData;
			routeData.reserve(trackpoints.size());

			trackpoint tp = trackpoints.front();

			float lastvalidElevation = std::numeric_limits<float>::quiet_NaN();;

			int row_last = -9999, col_last = -9999;

			auto centerLocation = track.getCenterLocation();
			float center_x, center_y;
			GEO_DATA_ERROR error = tiffHandler->getMetricCoordinates(centerLocation.first, centerLocation.second, center_x, center_y);

			if (error != GEO_DATA_ERROR::GEO_DATA_NO_ERROR)
				throw std::runtime_error("error while calculating metric coordinates for center location");

			for (auto& t : trackpoints)
			{
				//std::cout << std::format("Lat {}, Lon {}, Elevation {} at time {}\n", t.lat, t.lon, t.elevation, t.time);

				float elevation;

				GEO_DATA_ERROR error = tiffHandler->getElevation(t.lat, t.lon, elevation);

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

				tiffHandler->putTreckPoint(t.lat, t.lon);

				int row, col;

				GEO_DATA_ERROR pixelError = tiffHandler->getPixelCoordinate(t.lat, t.lon, row, col);

				bool samePoint = (row == row_last && col == col_last);


				if (pixelError == GEO_DATA_ERROR::GEO_DATA_NO_ERROR && !samePoint)
				{
					float gradient, distance;
					computeGradientDistance(tp, t, gradient, distance);
					float x, y;
					GEO_DATA_ERROR error = tiffHandler->getMetricCoordinates(t.lat, t.lon, x, y);

					if (error != GEO_DATA_ERROR::GEO_DATA_NO_ERROR)
						throw std::runtime_error(std::format("error while caclulating metric coordinates for {} {}", t.lat, t.lon));

					std::chrono::seconds sec_duration =
						std::chrono::duration_cast<std::chrono::seconds>(t.time.time_since_epoch());

					std::int64_t total_seconds = sec_duration.count();

					float total_distance = 0.0f;

					if (routeData.empty())
					{
						total_distance += distance;
					}
					else
					{
						total_distance = routeData.back().total_distance + distance;
					}

					route_point newPoint;
					newPoint.x = int(x);
					newPoint.y = int(y);
					newPoint.elevation = elevation;
					newPoint.total_elevation = 0.0f;
					newPoint.gradient = gradient;
					newPoint.distance = distance;
					newPoint.total_distance = total_distance;
					newPoint.total_seconds = total_seconds;

					routeData.push_back(newPoint);

					tp = t;

					row_last = row;
					col_last = col;
				}
			}

			std::cout << std::format("Saved points: {} vs reserved {}\n", routeData.size(), routeData.capacity());

			routeDataList[kvpair.first] = routeData;
		}
	}

	void smoothGradient(size_t windowSize = 21)
	{
		for (auto rdl : routeDataList)
		{
			auto rt = rdl.second;

			if (rt.empty()) return;

			size_t n = rt.size();
			std::vector<float> values(n);
			for (size_t i = 0; i < n; ++i) {
				values[i] = rt[i].gradient;
			}

			float sum = 0.0f;

			for (size_t ii = 0; ii < n; ++ii)
			{
				sum += values[ii];

				if (ii >= windowSize)
				{
					sum -= values[ii - windowSize];
				}

				if (ii < windowSize - 1)
				{
					rt[ii].gradient = 0.0f;
				}
				else
				{
					float average = sum / static_cast<float>(windowSize);
					rt[ii].gradient = average;
				}
			}
		}
	}

	float getMinRouteGradient()
	{
		float min_graident = (std::numeric_limits<float>::max)();

		for (auto rdl : routeDataList)
		{
			auto rt = rdl.second;

			auto minIt = std::ranges::min_element(rt,
				{}, [](const auto& t)
				{
					return t.gradient;
				});

			float mg = (*minIt).gradient;

			min_graident = (std::min)(mg, min_graident);
		}

		return min_graident;
	}

	float getMaxRouteGradient()
	{
		float max_gradient = (std::numeric_limits<float>::min)();

		for (auto rdl : routeDataList)
		{
			auto rt = rdl.second;

			auto maxIt = std::ranges::max_element(rt,
				{}, [](const auto& t)
				{
					return t.gradient;
				});

			float mg = (*maxIt).gradient;

			max_gradient = (std::max)(mg, max_gradient);
		}

		return max_gradient;
	}

	float getMeanRouteGradient()
	{
		size_t number_elements = 0;
		float total_sum = 0.0f;

		for (auto rdl : routeDataList)
		{
			auto rt = rdl.second;
			total_sum += std::accumulate(rt.begin(), rt.end(), 0.0f, [](float current_sum, const route_point& t) {
				return current_sum + t.gradient;
				});

			number_elements += rt.size();
		}

		float mean = total_sum / number_elements;

		return mean;
	}

	float getAverageElevation() const
	{
		double totalSum = 0.0;
		size_t totalPoints = 0;

		for (const auto& [id, points] : routeDataList)
		{
			totalSum += std::accumulate(points.begin(), points.end(), 0.0,
				[](double acc, const route_point& item) 
				{
					return acc + item.elevation;
				});

			totalPoints += points.size();
		}

		float average = (totalPoints > 0) ? static_cast<float>(totalSum / totalPoints) : 0.0f;
		return average;
	}

	std::vector<route_point>& operator[](std::string name)
	{
		return routeDataList[name];
	}
};