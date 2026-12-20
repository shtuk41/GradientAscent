#pragma once

#include <filesystem>
#include <format>
#include <iostream>
#include <limits>
#include <stdexcept>

#include <gdal.h>
#include <ogr_spatialref.h>
#include <gdal_utils.h>
#include <ogrsf_frmts.h>

#include <curl/curl.h>

#include <common_defs.h>
#include <activity_stream.h>
#include <mapContainer.h>

enum class GEO_DATA_ERROR
{
	GEO_DATA_NO_ERROR = 0,
	GEO_DATA_OUT_OF_BOUNDS = -1,
	GEO_DATA_INVALID_VALUE = -2
};

struct geo_point
{
	float lat;
	float lon;
	int pixel_x;
	int pixel_y;
	float elevation;
};

class geo_data_handler
{
public:
	virtual GEO_DATA_ERROR getElevation(float lat, float lon, float& eleevation) = 0;
};

class tiff_data_handler : public geo_data_handler
{
private:
	GDALDataset* poDataset;
	double adfGeoTransform[6];
	double adfInvGeoTransform[6];
public:
	tiff_data_handler(fs::path geoFilePath);
	~tiff_data_handler();

	GEO_DATA_ERROR getMetricCoordinates(float lat, float lon, float& x, float& y);
	GEO_DATA_ERROR getElevation(float lat, float lon, float& elevation);
	GEO_DATA_ERROR getPixelCoordinate(float lat, float lon, int& row, int& column);
	GEO_DATA_ERROR getMiddleXY(float& xOffset, float& yOffset);
	GEO_DATA_ERROR getCoordinates(float& minlat, float& maxlat, float& minlon, float& maxlon);
	void putTreckPoint(float lat, float lon);
};

size_t write_data(void* ptr, size_t size, size_t nmemb, void* stream);
bool ot_data_download(const std::string& filename, float minlat, float maxlat, float minlon, float maxlon, float delta);
inline float toRadians(float degree) { return degree * M_PI / 180.0f; }
GEO_DATA_ERROR computeGradientDistance(trackpoint& first, trackpoint& second, float& gradient, float& distance);

class os_data_handler
{
private:
	fs::path geoFilePath;
	fs::path gpkgPath;

	void createGpkg(fs::path& gpkgPath, float min_lon, float min_lat, float max_lon, float max_lat, bool override_if_exists);
public:
	os_data_handler(const fs::path &geoFilePath, float min_lon, float min_lat, float max_lon, float max_lat, bool override_if_exists);
	size_t fillMultipolygons(tiff_data_handler* tiff_data, map_container& container);
};

inline GEO_DATA_ERROR getTiffCoordinates(
    const std::string& tiffPath,
    float& minlat,
    float& maxlat,
    float& minlon,
    float& maxlon)
{
    GDALDataset* dataset = static_cast<GDALDataset*>(
        GDALOpen(tiffPath.c_str(), GA_ReadOnly));
    if (!dataset)
    {
        return GEO_DATA_ERROR::GEO_DATA_INVALID_VALUE;
    }

    double gt[6] = { 0.0 };
    if (dataset->GetGeoTransform(gt) != CE_None)
    {
        GDALClose(dataset);
        return GEO_DATA_ERROR::GEO_DATA_INVALID_VALUE;
    }

    const int width = dataset->GetRasterXSize();
    const int height = dataset->GetRasterYSize();
    if (width <= 0 || height <= 0)
    {
        GDALClose(dataset);
        return GEO_DATA_ERROR::GEO_DATA_INVALID_VALUE;
    }

    const double cornersX[4] = {
        gt[0],
        gt[0] + width * gt[1],
        gt[0] + height * gt[2],
        gt[0] + width * gt[1] + height * gt[2]
    };
    const double cornersY[4] = {
        gt[3],
        gt[3] + width * gt[4],
        gt[3] + height * gt[5],
        gt[3] + width * gt[4] + height * gt[5]
    };

    OGRCoordinateTransformation* transform = nullptr;
    const OGRSpatialReference* srcRef = dataset->GetSpatialRef();
    OGRSpatialReference dstRef;
    dstRef.SetWellKnownGeogCS("WGS84");
    dstRef.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER); // lon, lat

    if (srcRef && !srcRef->IsGeographic())
    {
        OGRSpatialReference srcCopy(*srcRef);
        srcCopy.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
        transform = OGRCreateCoordinateTransformation(&srcCopy, &dstRef);
    }

    double lonMin = 1e300;
    double lonMax = -1e300;
    double latMin = 1e300;
    double latMax = -1e300;

    for (int i = 0; i < 4; ++i)
    {
        double x = cornersX[i];
        double y = cornersY[i];

        if (transform && !transform->Transform(1, &x, &y))
        {
            OGRCoordinateTransformation::DestroyCT(transform);
            GDALClose(dataset);
            return GEO_DATA_ERROR::GEO_DATA_INVALID_VALUE;
        }

        lonMin = (std::min)(lonMin, x);
        lonMax = (std::max)(lonMax, x);
        latMin = (std::min)(latMin, y);
        latMax = (std::max)(latMax, y);
    }

    if (transform)
    {
        OGRCoordinateTransformation::DestroyCT(transform);
    }

    GDALClose(dataset);

    if (!std::isfinite(latMin) || !std::isfinite(latMax) ||
        !std::isfinite(lonMin) || !std::isfinite(lonMax))
    {
        return GEO_DATA_ERROR::GEO_DATA_INVALID_VALUE;
    }

    if (latMin < -90.0 || latMax > 90.0 || lonMin < -180.0 || lonMax > 180.0)
    {
        return GEO_DATA_ERROR::GEO_DATA_OUT_OF_BOUNDS;
    }

    minlat = static_cast<float>(latMin);
    maxlat = static_cast<float>(latMax);
    minlon = static_cast<float>(lonMin);
    maxlon = static_cast<float>(lonMax);

    return GEO_DATA_ERROR::GEO_DATA_NO_ERROR;
}
