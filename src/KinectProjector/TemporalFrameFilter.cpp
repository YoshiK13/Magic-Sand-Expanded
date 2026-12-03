/***********************************************************************
TemporalFrameFilter.cpp - Takes care of temporal filtering of colour images
Copyright (c) 2016-2017 Thomas Wolf and Rasmus R. Paulsen (people.compute.dtu.dk/rapa)

This file is part of the Magic Sand.

The Magic Sand is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the
License, or (at your option) any later version.

The Magic Sand is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
General Public License for more details.

You should have received a copy of the GNU General Public License along
with the Augmented Reality Sandbox; if not, write to the Free Software
Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA 02111-1307 USA
***********************************************************************/


#include "TemporalFrameFilter.h"
#include <algorithm>
#include "ofLog.h"

CTemporalFrameFilter::CTemporalFrameFilter()
{
	currentFrame = 0;
	validBuffer = false;
	sizeX = 0;
	sizeY = 0;
	nFrames = 0;
}

CTemporalFrameFilter::~CTemporalFrameFilter()
{
	ClearData();
}

void CTemporalFrameFilter::Init(int sx, int sy, int frames)
{
	ClearData();
	if (sx <= 0 || sy <= 0 || frames <= 0) {
		return;
	}
	sizeX = sx;
	sizeY = sy;
	nFrames = frames;
	const size_t pixelCount = static_cast<size_t>(sx) * static_cast<size_t>(sy);
	imgDataBuffer.assign(pixelCount * static_cast<size_t>(frames), 0);
	medianImg.assign(pixelCount, 0);
	accumImg.assign(pixelCount, 0);
	validBuffer = false;
	currentFrame = 0;
}

void CTemporalFrameFilter::NewFrame(unsigned char* imgData, int sx, int sy, int frames)
{
	if (!imgData || sx <= 0 || sy <= 0 || frames <= 0) {
		return;
	}
	if (imgDataBuffer.empty() || sx != sizeX || sy != sizeY || frames != nFrames)
	{
		ofLogVerbose("CTemporalFrameFilter") << "NewFrame(): No buffer allocated or size changed: allocating";
		Init(sx, sy, frames);
	}
	const size_t pixelCount = static_cast<size_t>(sizeX) * static_cast<size_t>(sizeY);
	const size_t offset = static_cast<size_t>(currentFrame) * pixelCount;
	for (size_t i = 0; i < pixelCount; ++i)
	{
		const unsigned int r = imgData[3 * i + 0];
		const unsigned int g = imgData[3 * i + 1];
		const unsigned int b = imgData[3 * i + 2];
		const unsigned char iv = static_cast<unsigned char>((r + g + b) / 3u);
		imgDataBuffer[offset + i] = iv;
	}

	currentFrame++;
	if (currentFrame >= nFrames)
	{
		validBuffer = true;
		currentFrame = 0;
	}
}

void CTemporalFrameFilter::NewColFrame(unsigned char* imgData, int sx, int sy, int frames /*= 50*/)
{
	// Both median and average outputs are grayscale; reuse single ring buffer (saves ~46 MB & avoids cache thrashing)
	NewFrame(imgData, sx, sy, frames);
}

int CTemporalFrameFilter::getBufferSize()
{
	return nFrames;
}

bool CTemporalFrameFilter::isValid()
{
	return validBuffer;
}

void CTemporalFrameFilter::ClearData()
{
	std::vector<unsigned char>().swap(imgDataBuffer);
	std::vector<unsigned char>().swap(medianImg);
	std::vector<uint32_t>().swap(accumImg);

	sizeX = 0;
	sizeY = 0;
	nFrames = 0;
	currentFrame = 0;
	validBuffer = false;
}

unsigned char* CTemporalFrameFilter::getMedianFilteredImage()
{
	if (!ComputeMedianImage())
		return nullptr;

	return medianImg.data();
}

unsigned char* CTemporalFrameFilter::getAverageFilteredColImage()
{
	if (!ComputeAverageImageCol())
		return nullptr;

	return medianImg.data();
}

bool CTemporalFrameFilter::ComputeMedianImage()
{
	if (!validBuffer || nFrames <= 0 || imgDataBuffer.empty() || medianImg.empty())
		return false;

	const size_t pixelCount = static_cast<size_t>(sizeX) * static_cast<size_t>(sizeY);
	std::vector<unsigned char> tvals(static_cast<size_t>(nFrames));
	const size_t mid = static_cast<size_t>(nFrames) / 2;

	for (size_t idx = 0; idx < pixelCount; ++idx)
	{
		for (int f = 0; f < nFrames; ++f)
		{
			tvals[static_cast<size_t>(f)] = imgDataBuffer[static_cast<size_t>(f) * pixelCount + idx];
		}
		std::nth_element(tvals.begin(), tvals.begin() + mid, tvals.end());
		if (nFrames % 2 != 0)
		{
			medianImg[idx] = tvals[mid];
		}
		else
		{
			auto maxIt = std::max_element(tvals.begin(), tvals.begin() + mid);
			medianImg[idx] = static_cast<unsigned char>((static_cast<unsigned int>(*maxIt) + static_cast<unsigned int>(tvals[mid])) / 2u);
		}
	}

	return true;
}

bool CTemporalFrameFilter::ComputeAverageImageCol()
{
	if (!validBuffer || nFrames <= 0 || imgDataBuffer.empty() || medianImg.empty())
		return false;

	const size_t pixelCount = static_cast<size_t>(sizeX) * static_cast<size_t>(sizeY);
	if (accumImg.size() != pixelCount)
	{
		accumImg.assign(pixelCount, 0);
	}
	else
	{
		std::fill(accumImg.begin(), accumImg.end(), 0u);
	}

	// Iterate frame-outer, pixel-inner so memory accesses are strictly sequential
	for (int f = 0; f < nFrames; ++f)
	{
		const unsigned char* framePtr = imgDataBuffer.data() + static_cast<size_t>(f) * pixelCount;
		for (size_t i = 0; i < pixelCount; ++i)
		{
			accumImg[i] += framePtr[i];
		}
	}

	const uint32_t denom = static_cast<uint32_t>(nFrames);
	for (size_t i = 0; i < pixelCount; ++i)
	{
		medianImg[i] = static_cast<unsigned char>(accumImg[i] / denom);
	}

	return true;
}
