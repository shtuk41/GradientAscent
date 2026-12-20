
#include <geo_data_handler.h>

tiff_data_handler::tiff_data_handler(fs::path geoFilePath)
{
	if (fs::exists(geoFilePath))
	{
		GDALDataset* poSrcDS = (GDALDataset*)GDALOpen(geoFilePath.string().c_str(), GA_ReadOnly);

		if (poSrcDS == nullptr)
		{
			throw std::runtime_error(std::format("Could not open the TIFF file! {}", geoFilePath.string()));
		}

		GDALDriver* poDriver = poSrcDS->GetDriver();

		std::filesystem::path copyPath = geoFilePath;
		copyPath.replace_filename(geoFilePath.stem().string() + "_copy" + geoFilePath.extension().string());

		poDataset = poDriver->CreateCopy(copyPath.string().c_str(), poSrcDS, FALSE, nullptr, nullptr, nullptr);

		if (poDataset->GetGeoTransform(adfGeoTransform) != CE_None)
		{
			GDALClose(poDataset);
			throw std::runtime_error(std::format("File {} lacks geospatial information!", geoFilePath.string()));
		}

		if (!GDALInvGeoTransform(adfGeoTransform, adfInvGeoTransform))
		{
			GDALClose(poDataset);
			throw std::runtime_error(std::format("File {}: Failed to invert the transform matrix!", geoFilePath.string()));
		}
	}
	else
	{
		throw std::runtime_error(std::format("file {} does not exist", geoFilePath.string()));
	}
}

tiff_data_handler::~tiff_data_handler()
{
	if (poDataset != nullptr)
	{
		GDALClose(poDataset);
	}
}

GEO_DATA_ERROR tiff_data_handler::getMetricCoordinates(float lat, float lon, float& x, float& y)
{
	OGRSpatialReference oSourceSRS;
	oSourceSRS.SetWellKnownGeogCS("WGS84");
	oSourceSRS.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER); // Force Lon, Lat

	OGRSpatialReference oTargetSRS;
	oTargetSRS.importFromEPSG(32615); // UTM Zone 15N for Minnesota
	oTargetSRS.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER); // Force Easting, Northing

	OGRCoordinateTransformation* poTransform = OGRCreateCoordinateTransformation(&oSourceSRS, &oTargetSRS);

	double x_metric = lon;
	double y_metric = lat;

	GEO_DATA_ERROR stastus = GEO_DATA_ERROR::GEO_DATA_NO_ERROR;


	if (poTransform && poTransform->Transform(1, &x_metric, &y_metric)) 
	{
		x = (float)x_metric;
		y = (float)y_metric;
	}
	else
	{
		stastus = GEO_DATA_ERROR::GEO_DATA_INVALID_VALUE;
	}

	OGRCoordinateTransformation::DestroyCT(poTransform);

	return stastus;

}


GEO_DATA_ERROR tiff_data_handler::getElevation(float lat, float lon, float& elevation)
{
	double dfPixel, dfLine;
	GDALApplyGeoTransform(adfInvGeoTransform, lon, lat, &dfPixel, &dfLine);

	int nPixel = static_cast<int>(dfPixel);
	int nLine = static_cast<int>(dfLine);

	if (nPixel < 0 || nPixel >= poDataset->GetRasterXSize() ||
		nLine < 0 || nLine >= poDataset->GetRasterYSize())
	{
		std::cout << std::format("The coordinate lat: {}, lon {} falls outside of this TIFF's boundaries!\n", lat, lon);
		return GEO_DATA_ERROR::GEO_DATA_OUT_OF_BOUNDS;
	}

	GDALRasterBand* poBand = poDataset->GetRasterBand(1);

	float elevationValue = std::numeric_limits<float>::quiet_NaN();

	poBand->RasterIO(GF_Read, nPixel, nLine, 1, 1, &elevationValue, 1, 1, GDT_Float32, 0, 0);

	int hasNoData = 0;
	double metaNoData = poBand->GetNoDataValue(&hasNoData);

	bool isInvalid = false;

	// 1. Check metadata-defined NoData value (if present)
	if (hasNoData && std::abs(elevationValue - static_cast<float>(metaNoData)) < 1e-5f)
	{
		isInvalid = true;
	}
	// 2. Check common de facto void markers found in the wild
	else if (elevationValue == 9999.0f || elevationValue == -9999.0f || std::isnan(elevationValue))
	{
		isInvalid = true;
	}

	if (isInvalid)
	{
		return GEO_DATA_ERROR::GEO_DATA_INVALID_VALUE;
	}
	else
	{
		elevation = elevationValue;
	}

	return GEO_DATA_ERROR::GEO_DATA_NO_ERROR;
}

GEO_DATA_ERROR tiff_data_handler::getPixelCoordinate(float lat, float lon, int& row, int& column)
{
	double dfPixel, dfLine;
	GDALApplyGeoTransform(adfInvGeoTransform, lon, lat, &dfPixel, &dfLine);

	column = static_cast<int>(dfLine);
	row = static_cast<int>(dfPixel);

	if (column < 0 || column >= poDataset->GetRasterYSize() ||
		row < 0 || row >= poDataset->GetRasterXSize())
	{
		std::cout << std::format("The coordinate lat: {}, lon {} falls outside of this TIFF's boundaries!\n", lat, lon);
		return GEO_DATA_ERROR::GEO_DATA_OUT_OF_BOUNDS;
	}

	return GEO_DATA_ERROR::GEO_DATA_NO_ERROR;
}

void tiff_data_handler::putTreckPoint(float lat, float lon)
{
	double dfPixel, dfLine;
	GDALApplyGeoTransform(adfInvGeoTransform, lon, lat, &dfPixel, &dfLine);

	int nPixel = static_cast<int>(dfPixel);
	int nLine = static_cast<int>(dfLine);

	if (nPixel < 0 || nPixel >= poDataset->GetRasterXSize() ||
		nLine < 0 || nLine >= poDataset->GetRasterYSize())
	{
		std::cout << std::format("The coordinate lat: {}, lon {} falls outside of this TIFF's boundaries!\n", lat, lon);
		return;
	}

	GDALRasterBand* poBand = poDataset->GetRasterBand(1);

	float pointValue = 9999.0f;

	CPLErr err = poBand->RasterIO(GF_Write, nPixel, nLine, 1, 1, &pointValue, 1, 1, GDT_Float32, 0, 0);

	if (err != CE_None)
	{
		std::cerr << "Failed to write pixel data.\n";
	}
}

GEO_DATA_ERROR tiff_data_handler::getMiddleXY(float& xOffset, float& yOffset)
{
	if (!poDataset)
	{
		return GEO_DATA_ERROR::GEO_DATA_INVALID_VALUE;
	}

	double gt[6];
	if (poDataset->GetGeoTransform(gt) != CE_None)
	{
		return GEO_DATA_ERROR::GEO_DATA_INVALID_VALUE;
	}

	int width = poDataset->GetRasterXSize();
	int height = poDataset->GetRasterYSize();

	if (width <= 0 || height <= 0)
	{
		return GEO_DATA_ERROR::GEO_DATA_OUT_OF_BOUNDS;
	}

	double midX = gt[0] + (width * 0.5) * gt[1] + (height * 0.5) * gt[2];
	double midY = gt[3] + (width * 0.5) * gt[4] + (height * 0.5) * gt[5];

	if (!std::isfinite(midX) || !std::isfinite(midY))
	{
		return GEO_DATA_ERROR::GEO_DATA_INVALID_VALUE;
	}

	const OGRSpatialReference* srcSRS = poDataset->GetSpatialRef();
	if (!srcSRS)
	{
		return GEO_DATA_ERROR::GEO_DATA_INVALID_VALUE;
	}

	// If the TIFF is in geographic coordinates (degrees), convert to UTM meters
	if (srcSRS->IsGeographic())
	{
		// Enforce traditional GIS axis order (Longitude = X, Latitude = Y)
		OGRSpatialReference srcClone = *srcSRS;
		srcClone.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);

		// Calculate appropriate UTM zone from longitude (midX) and hemisphere from latitude (midY)
		int utmZone = static_cast<int>(std::floor((midX + 180.0) / 6.0)) + 1;
		bool isNorth = (midY >= 0.0);

		OGRSpatialReference dstSRS;
		dstSRS.SetWellKnownGeogCS("WGS84");
		dstSRS.SetUTM(utmZone, isNorth ? 1 : 0);
		dstSRS.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);

		OGRCoordinateTransformation* poTransform = OGRCreateCoordinateTransformation(&srcClone, &dstSRS);
		if (!poTransform)
		{
			return GEO_DATA_ERROR::GEO_DATA_INVALID_VALUE;
		}

		if (!poTransform->Transform(1, &midX, &midY))
		{
			OGRCoordinateTransformation::DestroyCT(poTransform);
			return GEO_DATA_ERROR::GEO_DATA_OUT_OF_BOUNDS;
		}

		OGRCoordinateTransformation::DestroyCT(poTransform);
	}

	xOffset = static_cast<float>(midX);
	yOffset = static_cast<float>(-midY);

	return GEO_DATA_ERROR::GEO_DATA_NO_ERROR;
}

GEO_DATA_ERROR tiff_data_handler::getCoordinates(float& minlat, float& maxlat, float& minlon, float& maxlon)
{
	if (!poDataset) 
	{
		return GEO_DATA_ERROR::GEO_DATA_INVALID_VALUE;
	}

	double gt[6] = { 0.0 };
	if (poDataset->GetGeoTransform(gt) != CE_None)
	{
		return GEO_DATA_ERROR::GEO_DATA_INVALID_VALUE;
	}

	const int width = poDataset->GetRasterXSize();
	const int height = poDataset->GetRasterYSize();
	if (width <= 0 || height <= 0)
	{
		return GEO_DATA_ERROR::GEO_DATA_INVALID_VALUE;
	}

	const double x0 = gt[0];
	const double y0 = gt[3];
	const double x1 = gt[0] + width * gt[1] + height * gt[2];
	const double y1 = gt[3] + width * gt[4] + height * gt[5];

	const double lon_min = std::min(x0, x1);
	const double lon_max = std::max(x0, x1);
	const double lat_min = std::min(y0, y1);
	const double lat_max = std::max(y0, y1);

	// Optional: reproject to EPSG:4326 if m_dataset is not already geographic
	// OGRSpatialReference src, dst; ...

	if (!std::isfinite(lat_min) || !std::isfinite(lat_max) ||
		!std::isfinite(lon_min) || !std::isfinite(lon_max))
	{
		return GEO_DATA_ERROR::GEO_DATA_INVALID_VALUE;
	}

	if (lat_min < -90.0 || lat_max > 90.0 || lon_min < -180.0 || lon_max > 180.0)
	{
		return GEO_DATA_ERROR::GEO_DATA_OUT_OF_BOUNDS;
	}

	minlat = static_cast<float>(lat_min);
	maxlat = static_cast<float>(lat_max);
	minlon = static_cast<float>(lon_min);
	maxlon = static_cast<float>(lon_max);

	return GEO_DATA_ERROR::GEO_DATA_NO_ERROR;
}

