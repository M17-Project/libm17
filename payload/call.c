// SPDX-License-Identifier: GPL-2.0-or-later
//--------------------------------------------------------------------
// M17 C library - payload/call.c
//
// This file contains:
// - callsign encoders and decoders
//
// Wojciech Kaczmarski, SP5WWP
// M17 Project, 9 December 2026
//--------------------------------------------------------------------
#include <string.h>
#include "m17.h"

/**
 * @brief Decode a 48-bit value (stored as uint64_t) into callsign string.
 * 
 * @param outp Decoded callsign string (null-terminated). Must be at least 10 bytes long and pre-allocated by the caller.
 *   The reserved addresses (0 and 40^9) and the application range decode into an empty string.
 * @param inp Encoded value.
 */
void decode_callsign_value(char *outp, uint64_t inp)
{
    uint64_t encoded=inp;
    uint8_t start=0; //where to put the first decoded, non-# character

	//address range check
	if(encoded>=U40_9)
	{
        if(encoded==0xFFFFFFFFFFFF) //broadcast special address
        {
            memcpy(outp, "@ALL", 5);
            return;
        }
        else if(encoded>U40_9 && encoded<U40_9_8) //#-address range
        {
            start=1;
            encoded-=U40_9;
            outp[0]='#';
        }
        else //reserved address 40^9 and the application range
        {
            outp[0]=0;
            return;
        }
	}

	//decode the callsign
	uint8_t i=start;
	while(encoded>0)
	{
		outp[i]=CHAR_MAP[encoded%40];
		encoded/=40;
		i++;
	}
	outp[i]=0;
}

/**
 * @brief Decode a 6-byte long array (big-endian) into callsign string.
 * 
 * @param outp Decoded callsign string (null-terminated). Must be at least 10 bytes long and pre-allocated by the caller.
 * @param inp Pointer to a byte array holding the encoded value (big-endian).
 */
void decode_callsign_bytes(char *outp, const uint8_t inp[6])
{
	uint64_t encoded=0;

	//repack the data to a uint64_t
	for(uint8_t i=0; i<6; i++)
		encoded|=(uint64_t)inp[5-i]<<(8*i);

	decode_callsign_value(outp, encoded);
}

//is the string "@ALL", in any case?
static uint8_t is_broadcast(const char *inp)
{
    const char *all="@ALL";

    for(uint8_t i=0; i<4; i++)
    {
        char c=inp[i];
        if(c>='a' && c<='z')
            c-='a'-'A';
        if(c!=all[i])
            return 0;
    }

    return inp[4]==0;
}

/**
 * @brief Encode callsign string into a 48-bit value, stored as uint64_t.
 * 
 * @param out Pointer to a uint64_t variable for the encoded value.
 * @param inp Callsign string (null-terminated): a Standard callsign of up to 9 characters,
 *   "#" followed by up to 8 characters (a hash address), or "@ALL" (the broadcast address).
 *   Lowercase letters are accepted.
 * @return int8_t 0: success, -1: the callsign cannot be encoded (out is unchanged).
 */
int8_t encode_callsign_value(uint64_t *out, const char *inp)
{
    if(out==NULL || inp==NULL)
        return -1;

    //a special address that's encoded differently
    if(is_broadcast(inp))
    {
        *out=0xFFFFFFFFFFFF;
        return 0;
    }

    //assert inp length: 9 characters, or # and 8 characters
    size_t len=strlen(inp);
    if(len>9)
        return -1;

    const uint8_t charMap[41]=CHAR_MAP;

    uint64_t tmp=0;
    uint8_t start=0; //where's the first char of the address? this excludes the leading #, if present

    //check if the address is in the hash-space
    if(inp[0]=='#')
        start=1;

    for(int8_t i=(int8_t)len-1; i>=start; i--)
    {
        char c=inp[i];
        if(c>='a' && c<='z') //lowercase letters are accepted
            c-='a'-'A';

        uint8_t val=0xFF;
        for(uint8_t j=0; j<40; j++)
        {
            if(c==charMap[j])
            {
                val=j;
                break;
            }
        }
        if(val==0xFF) //not in the alphabet
            return -1;

        tmp=tmp*40+val;
    }

    if(tmp==0) //empty or only spaces: the reserved address
        return -1;

    if(start) //starts with a hash?
        tmp+=U40_9; //40^9

    *out=tmp;
    return 0;
}

/**
 * @brief Encode callsign string and store in a 6-byte array (big-endian)
 * 
 * @param out Pointer to a byte array for the encoded value (big-endian).
 * @param inp Callsign string (null-terminated), as for encode_callsign_value().
 * @return int8_t 0: success, -1: the callsign cannot be encoded (out is unchanged).
 */
int8_t encode_callsign_bytes(uint8_t out[6], const char *inp)
{
    uint64_t tmp=0;

    if(encode_callsign_value(&tmp, inp))
    {
        return -1;
    }

	for(uint8_t i=0; i<6; i++)
    	out[5-i]=(tmp>>(8*i))&0xFF;
    	
    return 0;
}
