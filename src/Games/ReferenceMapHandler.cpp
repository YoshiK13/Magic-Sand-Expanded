/***********************************************************************
ReferenceMapHandler.cpp - Part of the Sandbox mapping / Island game
Copyright (c) 2017  Rasmus R. Paulsen (people.compute.dtu.dk/rapa)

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


#include "ReferenceMapHandler.h"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include "ofMain.h"


CReferenceMapHandler::CReferenceMapHandler()
{
	DefaultMap = 0;
	ActualMap = DefaultMap;
	CycleMode = 0;
}


CReferenceMapHandler::~CReferenceMapHandler()
{
}


void CReferenceMapHandler::Init()
{
	ReadFromFile();
	std::cout << "read " << ReferenceMaps.size() << " reference maps" << std::endl;
}

int CReferenceMapHandler::GetActualRef()
{
	if (ReferenceMaps.empty())
		return -1;

	if (CycleMode == 2)
	{
		if (IDList.size() != ReferenceMaps.size())
		{
			PermuteMapOrder();
		}
		if (ActualMap >= 0 && ActualMap < static_cast<int>(IDList.size()))
		{
			return IDList[ActualMap];
		}
		return IDList[0];
	}

	if (ActualMap < 0 || ActualMap >= static_cast<int>(ReferenceMaps.size()))
	{
		ActualMap = 0;
	}
	return ActualMap;
}

void CReferenceMapHandler::CycleMap()
{
	if (ReferenceMaps.empty())
		return;

	if (CycleMode == 0)
		return;
	if (CycleMode == 1)
	{
		ActualMap++;
		if (ActualMap >= static_cast<int>(ReferenceMaps.size()))
			ActualMap = 0;
	}
	if (CycleMode == 2)
	{
		if (IDList.size() != ReferenceMaps.size())
		{
			PermuteMapOrder();
			ActualMap = -1;
		}
		ActualMap++;
		if (ActualMap >= static_cast<int>(ReferenceMaps.size()))
		{
			ActualMap = 0;
			PermuteMapOrder();
		}
	}
}

void CReferenceMapHandler::PermuteMapOrder()
{
	if (ReferenceMaps.empty())
	{
		IDList.clear();
		return;
	}
	IDList.resize(ReferenceMaps.size());

	for (size_t i = 0; i < ReferenceMaps.size(); i++)
	{
		IDList[i] = static_cast<int>(i);
	}
	std::random_device rd;
	std::mt19937 rng(rd());
	std::shuffle(IDList.begin(), IDList.end(), rng);
}

bool CReferenceMapHandler::WriteToFile()
{
	std::string refName = "mapGame/ReferenceData/MapReferenceSettings.xml";
	std::string dir = ofFilePath::getEnclosingDirectory(ofToDataPath(refName, true), false);
	if (!dir.empty() && !ofDirectory::doesDirectoryExist(dir, false))
	{
		ofDirectory::createDirectory(dir, false, true);
	}

	ofXml XMLOut;
	auto root = XMLOut.appendChild("MapReferenceSettings");
	root.appendChild("DefaultMap").set(DefaultMap);

	auto mapsNode = root.appendChild("maps");

	const size_t count = std::min(ReferenceMaps.size(), ReferenceNames.size());
	for (size_t i = 0; i < count; i++)
	{
		auto mapNode = mapsNode.appendChild("map");
		mapNode.setAttribute("id", ofToString(i));
		mapNode.appendChild("MapName").set(ReferenceNames[i]);
		mapNode.appendChild("GroundTruth").set(ReferenceMaps[i]);
	}

	bool ok = XMLOut.save(refName);
	if (!ok)
	{
		ofLogError("CReferenceMapHandler") << "Failed to save reference settings to " << ofToDataPath(refName, true);
	}
	return ok;
}


bool CReferenceMapHandler::ReadFromFile()
{
	std::string refName = "mapGame/ReferenceData/MapReferenceSettings.xml";

	ReferenceNames.clear();
	ReferenceMaps.clear();
	IDList.clear();

	ofXml XMLIn;
	if (!XMLIn.load(refName))
	{
		std::cout << "Could not read " << refName << std::endl;
		return false;
	}

	auto root = XMLIn.getChild("MapReferenceSettings");
	if (!root)
	{
		std::cout << "Invalid MapReferenceSettings XML in " << refName << std::endl;
		return false;
	}

	DefaultMap = root.getChild("DefaultMap").getIntValue();
	ActualMap = DefaultMap;

	auto mapsNode = root.getChild("maps");
	if (!mapsNode)
	{
		std::cout << "Invalid MapReferenceSettings XML (missing maps) in " << refName << std::endl;
		return false;
	}
	for (auto& mapNode : mapsNode.getChildren("map"))
	{
		std::string rn = mapNode.getChild("MapName").getValue();
		std::string rGT = ofFilePath::getFileName(mapNode.getChild("GroundTruth").getValue());
		if (rn.empty() || rGT.empty())
		{
			ofLogWarning("CReferenceMapHandler") << "Skipping malformed map entry in " << refName;
			continue;
		}

		ReferenceNames.push_back(rn);
		ReferenceMaps.push_back(rGT);
	}

	return true;
}

void CReferenceMapHandler::SetCycleMode(int mode)
{
	CycleMode = mode;

	if (CycleMode == 2)
	{
		PermuteMapOrder();
		ActualMap = -1;
	}
}

