// SPDX-License-Identifier: GPL-2.0-or-later
//--------------------------------------------------------------------
// M17 C library - payload/lsf.c
//
// This file contains:
// - Link Setup Frame related functions
//
// Wojciech Kaczmarski, SP5WWP
// M17 Foundation, 9 December 2026
//--------------------------------------------------------------------
#include "m17.h"

/**
 * @brief Clamp a float to a range. NaN maps to the lower bound.
 *
 * @param x Input value.
 * @param lo Lower bound.
 * @param hi Upper bound.
 * @return float Clamped value.
 */
static float clampf(float x, float lo, float hi)
{
	if(!(x >= lo)) return lo; //also catches NaN
	if(x > hi) return hi;
	return x;
}

/**
 * @brief Read a signed, 24-bit, big-endian two's complement value.
 * Independent of host byte order.
 *
 * @param b Pointer to 3 bytes, MSB first.
 * @return int32_t Sign-extended value.
 */
static int32_t s24_be(const uint8_t b[3])
{
	uint32_t u = ((uint32_t)b[0]<<16) | ((uint32_t)b[1]<<8) | b[2];

	return (int32_t)u - (int32_t)((u & 0x800000UL) << 1); //sign extension
}

/**
 * @brief Update LSF CRC.
 * 
 * @param lsf Pointer to an LSF struct.
 */
void update_LSF_CRC(lsf_t *lsf)
{
	uint16_t lsf_crc = LSF_CRC(lsf);
	lsf->crc[0] = lsf_crc >> 8;
	lsf->crc[1] = lsf_crc & 0xFF;
}

/**
 * @brief Fill LSF data structure.
 * 
 * @param lsf Pointer to an LSF struct.
 * @param src Pointer to the source callsign.
 * @param dst Pointer to the destination callsign.
 * @param type Value of the LSF TYPE field.
 * @param meta Pointer to a 14-byte array for META field contents.
 *   NULL pointer zeros out META field.
 * @return int8_t 0: success, -1: a callsign could not be encoded, or the source is a hash address (LSF left unchanged).
 */
int8_t set_LSF(lsf_t *lsf, const char *src, const char *dst, uint16_t type, const uint8_t meta[14])
{
	uint8_t src_b[6], dst_b[6];

	//encode both callsigns first, so that a failure leaves the LSF untouched
	//a hash address shall not be used as a source address
	if(src==NULL || dst==NULL || src[0]=='#' || encode_callsign_bytes(src_b, src) || encode_callsign_bytes(dst_b, dst))
		return -1;

	memcpy(lsf->src, src_b, 6);
	memcpy(lsf->dst, dst_b, 6);

	lsf->type[0] = type >> 8;
	lsf->type[1] = type & 0xFF;

	if(meta!=NULL)
		memcpy(lsf->meta, meta, 14);
	else
		memset(lsf->meta, 0, 14);

	update_LSF_CRC(lsf);

	return 0;
}

/**
 * @brief Fill the LSF META field and update the CRC.
 * 
 * @param lsf Pointer to an LSF struct.
 * @param meta Pointer to a 14-byte array for META field contents.
 *   NULL pointer zeros out META field.
 */
void set_LSF_meta(lsf_t *lsf, const uint8_t meta[14])
{
	if(meta!=NULL)
		memcpy(lsf->meta, meta, 14);
	else
		memset(lsf->meta, 0, 14);

	update_LSF_CRC(lsf);
}

/**
 * @brief Fill the LSF META field with position data and update the CRC.
 * 
 * @param lsf Pointer to an LSF struct.
 * @param data_source Data source (4 bits, higher bits are ignored).
 * @param station_type Type of the transmitting station (4 bits, higher bits are ignored).
 * @param lat Latitude in degrees.
 * @param lon Longitude in degrees.
 * @param validity Data validity field (4 bits, higher bits are ignored).
 * @param altitude Altitude in meters.
 * @param bearing Bearing in degrees.
 * @param speed Speed in kilometers per hour.
 * @param radius Position uncertainty in meters.
 * 
 */
void set_LSF_meta_position(lsf_t *lsf, const uint8_t data_source, const uint8_t station_type,
	const float lat, const float lon, const uint8_t validity, const float altitude, const uint16_t bearing, const float speed, float radius)
{
	uint8_t tmp[14] = {0};

	tmp[0] = ((data_source & 0x0F)<<4) | (station_type & 0x0F);

    tmp[1] |= (validity & 0x0F)<<4;								//gnss data validity field
	static const float radius_lut[8] =
	{
		1.0f, 2.0f, 4.0f, 8.0f,
		16.0f, 32.0f, 64.0f, 128.0f
	};

	uint8_t log_r = 7;
	for (uint8_t i = 0; i < 8; i++)
	{
		if (radius <= radius_lut[i])
		{
			log_r = i;
			break;
		}
	}
    tmp[1] |= log_r<<1;									//log2 radius
    tmp[1] |= (bearing>>8)&1;							//bearing MSB

    tmp[2] = bearing&0xFF;								//bearing LSB

    int32_t lat_tmp, lon_tmp;							//lat, lon
    lat_tmp = (int32_t)(clampf(lat, -90.0f, 90.0f)/90.0f * 8388607.0f);
	lon_tmp = (int32_t)(clampf(lon, -180.0f, 180.0f)/180.0f * 8388607.0f);

	tmp[3] = (lat_tmp >> 16) & 0xFF;
	tmp[4] = (lat_tmp >> 8) & 0xFF;
	tmp[5] = lat_tmp & 0xFF;

	tmp[6] = (lon_tmp >> 16) & 0xFF;
	tmp[7] = (lon_tmp >> 8) & 0xFF;
	tmp[8] = lon_tmp & 0xFF;

    uint16_t alt = (uint16_t)roundf((500.0f + clampf(altitude, -500.0f, 32267.5f))*2.0f);	//altitude
	tmp[9] = alt>>8;
    tmp[10] = alt&0xFF;

    uint16_t spd = (uint16_t)roundf(clampf(speed, 0.0f, 2047.5f)*2.0f);					//speed
	tmp[11] = spd>>4;
    tmp[12] = (spd&0xFF)<<4;

    tmp[12] &= ~((uint8_t)0x0F);												//reserved
    tmp[13] = 0;

	set_LSF_meta(lsf, tmp);
}

/**
 * @brief Fill the LSF META field with Extended Callsign Data and update the CRC.
 * 
 * @param lsf Pointer to an LSF struct.
 * @param cf1 Callsign Field 1.
 * @param cf2 Callsign Field 2 (optional, NULL or an empty string: unused, filled with 0x00).
 * @return int8_t 0: success, -1: a callsign could not be encoded (LSF left unchanged).
 */
int8_t set_LSF_meta_ecd(lsf_t *lsf, const char *cf1, const char *cf2)
{
	uint8_t tmp[14] = {0};

	if(cf1==NULL || encode_callsign_bytes(&tmp[0], cf1))
		return -1;

	if(cf2!=NULL && cf2[0]!=0 && encode_callsign_bytes(&tmp[6], cf2))
		return -1;

	set_LSF_meta(lsf, tmp);

	return 0;
}

/**
 * @brief Fill the LSF META field with nonce and update the CRC.
 * 
 * @param lsf Pointer to an LSF struct.
 * @param ts Timestamp (Unix epoch).
 * @param rand Random, 10-byte vector.
 */
void set_LSF_meta_nonce(lsf_t *lsf, time_t ts, const uint8_t rand[10])
{
	uint8_t tmp[14] = {0};
	uint32_t ts_2020 = (uint32_t)ts - 1577836800UL; //convert to 2020 epoch

	//copy the timestamp MSB to LSB (big-endian)
	for(uint8_t i=0; i<4; i++)
		tmp[i] = ts_2020 >> (24-(i*8));
	
	//copy the 10-byte random part
	memcpy(&tmp[4], rand, 10);

	set_LSF_meta(lsf, tmp);
}

/**
 * @brief Decode the LSF META position data.
 * 
 * @param data_source Data source.
 * @param station_type Type of the transmitting station.
 * @param lat Latitude in degrees.
 * @param lon Longitude in degrees.
 * @param validity Data validity field.
 * @param altitude Altitude in meters.
 * @param bearing Bearing in degrees.
 * @param speed Speed in kilometers per hour.
 * @param radius Position uncertainty in meters.
 * @param lsf Pointer to an LSF struct.
 * @return int8_t 0 if CRC is valid, -1 otherwise.
 */
int8_t get_LSF_meta_position(uint8_t *data_source, uint8_t *station_type,
	float *lat, float *lon, uint8_t *validity, float *altitude, uint16_t *bearing, float *speed, float *radius, const lsf_t *lsf)
{
	if(CRC_M17((const uint8_t*)lsf, sizeof(*lsf)))
		return -1;

	static const float radius_lut[8] =
	{
		1.0f, 2.0f, 4.0f, 8.0f,
		16.0f, 32.0f, 64.0f, 128.0f
	};

	const uint8_t *tmp = lsf->meta;

	if(data_source!=NULL) *data_source = (tmp[0]&0xF0)>>4;
	if(station_type!=NULL) *station_type = tmp[0]&0x0F;

	if(validity!=NULL) *validity = (tmp[1]&0xF0)>>4;

	if(radius!=NULL) *radius = radius_lut[(tmp[1] >> 1) & 0x7];

	if(bearing!=NULL) *bearing = ((uint16_t)(tmp[1] & 1) << 8) | tmp[2];

	if(lat!=NULL) *lat = s24_be(&tmp[3])/8388607.0f * 90.0f;

	if(lon!=NULL) *lon = s24_be(&tmp[6])/8388607.0f * 180.0f;

	if(altitude!=NULL) *altitude = -500.0f + ((((uint16_t)tmp[9])<<8)+tmp[10]) / 2.0f;

	if(speed!=NULL) *speed = ((((uint16_t)tmp[11])<<4)+((tmp[12]&0xF0)>>4)) / 2.0f;

	return 0;
}
