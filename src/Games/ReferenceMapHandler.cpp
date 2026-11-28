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
			ActualMap = 0;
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
	XMLOut.addChild("MapReferenceSettings");
	XMLOut.setTo("MapReferenceSettings");
	XMLOut.addValue("DefaultMap", 0);

	XMLOut.addChild("maps");
	XMLOut.setTo("maps");

	const size_t count = std::min(ReferenceMaps.size(), ReferenceNames.size());
	for (size_t i = 0; i < count; i++)
	{
		XMLOut.addChild("map");
		XMLOut.setTo("map["+ ofToString(i) +"]");
		XMLOut.setAttribute("id", ofToString(i));
		XMLOut.addValue("MapName", ReferenceNames[i]);
		XMLOut.addValue("GroundTruth", ReferenceMaps[i]);
		XMLOut.setToParent();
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

	ofXml XMLIn;
	if (!XMLIn.load(refName))
	{
		std::cout << "Could not read " << refName << std::endl;
		return false;
	}

	if (!XMLIn.setTo("MapReferenceSettings"))
	{
		std::cout << "Invalid MapReferenceSettings XML in " << refName << std::endl;
		return false;
	}

	DefaultMap = XMLIn.getValue<int>("DefaultMap");
	ActualMap = DefaultMap;

	if (!XMLIn.setTo("maps"))
	{
		std::cout << "Invalid MapReferenceSettings XML (missing maps) in " << refName << std::endl;
		return false;
	}

	int nmaps = XMLIn.getNumChildren(); // how many do you have?

	for (int i = 0; i < nmaps; i++)
	{
		XMLIn.setTo("map[" + ofToString(i) + "]");
		std::string rn = XMLIn.getValue<string>("MapName");
		std::string rGT = XMLIn.getValue<string>("GroundTruth");

		ReferenceNames.push_back(rn);
		ReferenceMaps.push_back(rGT);

		XMLIn.setToParent();
	}

	return true;
}

void CReferenceMapHandler::SetCycleMode(int mode)
{
	CycleMode = mode;

	if (CycleMode == 2)
	{
		PermuteMapOrder();
	}
}

