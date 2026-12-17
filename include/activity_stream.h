#pragma once

#include <rapidxml/rapidxml.hpp>

#include <algorithm>
#include <chrono>
#include <Filesystem>
#include <format>
#include <fstream>
#include <limits>
#include <ranges>
#include <stdexcept>
#include <tuple>
#include <vector>
#include <utility>

#include <common_defs.h>

/// <summary>
/// This class represents a single point or activity in stream
/// </summary>
struct trackpoint
{
	float elevation;
	std::chrono::system_clock::time_point time;
	float lat;
	float lon;
};

/// <summary>
/// Abstract container for activity
/// </summary>
class activity
{
protected:

	std::vector<trackpoint> trackpoints;
public:
	virtual std::vector<trackpoint>  getTrackpoints()
	{
		return trackpoints;
	}

	virtual std::vector<float> getElevations()
	{
		auto elevation_view = trackpoints | std::views::transform(&trackpoint::elevation);
		std::vector<float> elevations(elevation_view.begin(), elevation_view.end());
		return elevations;
				
	}

	virtual std::vector<std::chrono::system_clock::time_point> getTimepoints()
	{
		auto timepoint_view = trackpoints | std::views::transform(&trackpoint::time);
		std::vector< std::chrono::system_clock::time_point> timepoints(timepoint_view.begin(), timepoint_view.end());
		return timepoints;
	}

	virtual std::vector<std::pair<float, float>> getPositions()
	{
		auto position_view = trackpoints | std::views::transform([](const auto& tp) { return std::make_pair(tp.lat, tp.lon);});
		std::vector<std::pair<float, float>> positions(position_view.begin(), position_view.end());
		return positions;
	}

	virtual std::pair<float, float> getCenterLocation()
	{
		// Capture by const reference to avoid copying the whole collection
		const auto& positions = getPositions();

		if (positions.empty())
			return { 0.0f, 0.0f }; // Clean brace initialization

		float lat = 0.0f;
		float lon = 0.0f;

		// Use const auto& to prevent copying pairs on every loop iteration
		for (const auto& loc : positions)
		{
			lat += loc.first;
			lon += loc.second;
		}

		// Cast size to float explicitly to avoid implicit conversion warnings
		const float count = static_cast<float>(positions.size());

		return { lat / count, lon / count };
	}

	virtual std::tuple<float, float, float, float> getMinMaxLatLon() const
	{
		if (trackpoints.size() == 0)
			return { invalid_float_value, invalid_float_value, invalid_float_value, invalid_float_value };

		float minlat = trackpoints[0].lat;
		float maxlat = trackpoints[0].lat;
		float minlon = trackpoints[0].lon;
		float maxlon = trackpoints[0].lon;

		for (const trackpoint& pt : trackpoints)
		{
			if (pt.lat < minlat)
				minlat = pt.lat;
			if (pt.lat > maxlat)
				maxlat = pt.lat;
			if (pt.lon < minlon)
				minlon = pt.lon;
			if (pt.lon > maxlon)
				maxlon = pt.lon;
		}

		return { minlat, maxlat, minlon, maxlon };
 	}
};

/// <summary>
/// Container for gpx data.  TODO: Not sure what to do about trek segments yet.
/// </summary>
class gpx : public activity
{
private:

	void parseFile(fs::path gpxFilePath)
	{
		std::ifstream file(gpxFilePath.c_str());
		
		if (!file.is_open()) {
			throw std::runtime_error("Failed to open config.xml");
		}

		std::vector<char> buffer((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
		buffer.push_back('\0');

		rapidxml::xml_document<> doc;
		try 
		{
			// parse<0> indicates default parsing flags
			doc.parse<0>(&buffer[0]);
		}
		catch (const rapidxml::parse_error& e) 
		{
			std::string error = "Parse error: " + std::string(e.what()) + " at " + e.where<char>();
			throw std::runtime_error(error);
		}

		rapidxml::xml_node<>* root_node = doc.first_node("gpx");
		if (!root_node) 
		{
			throw std::runtime_error("Root node 'gpx' not found.");
		}

		//rapidxml::xml_attribute<>* ver_attr = root_node->first_attribute("version");
		//if (ver_attr) {
		//	std::cout << "Config Version: " << ver_attr->value() << "\n\n";
		//}

		rapidxml::xml_node<>* trk_node = root_node->first_node("trk");
		rapidxml::xml_node<>* trkseg_node = trk_node->first_node("trkseg");
		
		if (trkseg_node) 
		{
			size_t trkpt_count = 0;
			for (auto* node = trkseg_node->first_node("trkpt"); node; node = node->next_sibling("trkpt")) {
				++trkpt_count;
			}

			trackpoints.clear();
			trackpoints.reserve(trkpt_count);


			for (rapidxml::xml_node<>* trkpt_node = trkseg_node->first_node("trkpt");
				trkpt_node;
				trkpt_node = trkpt_node->next_sibling("trkpt")) 
			{

				rapidxml::xml_attribute<>* lat_attribute = trkpt_node->first_attribute("lat");
				rapidxml::xml_attribute<>* lon_attribute = trkpt_node->first_attribute("lon");
				
				rapidxml::xml_node<>* ele_node = trkpt_node->first_node("ele");
				rapidxml::xml_node<>* time_node = trkpt_node->first_node("time");

				trackpoint t;

				t.lat = lat_attribute ? std::stof(lat_attribute->value()) : invalid_float_value;
				t.lon = lon_attribute ? std::stof(lon_attribute->value()) : invalid_float_value;;
				t.elevation = ele_node ? std::stof(ele_node->value()) : invalid_float_value;
				
				if (time_node)
				{
					std::istringstream time_stream(time_node->value());
					std::chrono::sys_seconds parsed_seconds;

					if ((time_stream >> std::chrono::parse("%FT%TZ", parsed_seconds))) 
					//	(time_stream >> std::chrono::parse("%FT%T%Ez", parsed_seconds) ||
					//	(time_stream >> std::chrono::parse("%FT%T%z", parsed_seconds)))))
					{
						t.time = parsed_seconds;
					}
					else
					{
						t.time = std::chrono::system_clock::now();
					}
				}
				else
				{
					t.time = std::chrono::system_clock::now();
				}

				trackpoints.push_back(t);
			}
		}
	}

public:
	gpx() {}
	gpx(fs::path gpxFilePath)
	{
		if (fs::exists(gpxFilePath))
		{
			parseFile(gpxFilePath);
			return;
		}

		throw std::runtime_error(std::format("file {} does not exist", gpxFilePath.string()));
	}
};