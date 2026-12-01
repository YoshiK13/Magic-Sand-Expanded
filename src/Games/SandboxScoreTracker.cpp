/***********************************************************************
SandboxScoreTracker.h - Keep tracks of score for the Sandbox games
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

#include "SandboxScoreTracker.h"

#include <algorithm>
#include <iostream>
#include <fstream>
#include <numeric>
#include <sstream>
#include <time.h>
#include "ofMain.h"

CSandboxScoreTracker::CSandboxScoreTracker()
{
	wasHiScore = false;
}

CSandboxScoreTracker::~CSandboxScoreTracker()
{
}

std::string CSandboxScoreTracker::GetDateTimeString()
{
	time_t t = time(0);   // get time now
	struct tm * now = localtime(&t);
	std::stringstream ss;

	ss << now->tm_mday << '-'
		<< (now->tm_mon + 1) << '-'
		<< (now->tm_year + 1900) << '-'
		<< now->tm_hour << '-'
		<< now->tm_min << '-'
		<< now->tm_sec;
	return ss.str();
}


bool CSandboxScoreTracker::AddScore(int score, std::string &scoreImage)
{
	wasHiScore = false;
	scores.push_back(score);
	scoreImages.push_back(scoreImage);
	std::string scDate = GetDateTimeString();
	scoreDates.push_back(scDate);

	// slow way to sort
	int p = scores.size() - 1;
	while (p > 0)
	{
		if (scores[p - 1] < score)
		{
			// Shuffle
			int ts = scores[p - 1];
			std::string tt = scoreImages[p - 1];
			std::string td = scoreDates[p - 1];
			scores[p - 1] = score;
			scoreImages[p - 1] = scoreImage;
			scoreDates[p - 1] = scDate;
			scores[p] = ts;
			scoreImages[p] = tt;
			scoreDates[p] = td;
		}
		p--;
	}
	if (scores[0] == score)
		wasHiScore = true;

	return wasHiScore;
}

bool CSandboxScoreTracker::WasHiScore()
{
	return wasHiScore;
}

int CSandboxScoreTracker::getNumberOfScore()
{
	return scores.size();
}

int CSandboxScoreTracker::getScore(int idx)
{
	return scores[idx];
}

std::string CSandboxScoreTracker::getScoreImage(int idx)
{
	return scoreImages[idx];
}

bool CSandboxScoreTracker::SaveScoresXML(std::string &fname)
{
	std::string dir = ofFilePath::getEnclosingDirectory(ofToDataPath(fname, true), false);
	if (!dir.empty() && !ofDirectory::doesDirectoryExist(dir, false))
	{
		ofDirectory::createDirectory(dir, false, true);
	}
	ofXml XMLOut;
	auto scoresNode = XMLOut.appendChild("scores");

	for (int i = 0; i < scores.size(); i++)
	{
		auto scoreNode = scoresNode.appendChild("score");
		scoreNode.setAttribute("id", ofToString(i));
		scoreNode.appendChild("value").set(scores[i]);
		scoreNode.appendChild("image").set(scoreImages[i]);
		scoreNode.appendChild("date").set(scoreDates[i]);
	}
	bool ok = XMLOut.save(fname);
	if (!ok)
	{
		ofLogError("CSandboxScoreTracker") << "Failed to save scores XML to " << ofToDataPath(fname, true);
	}
	return ok;
}

bool CSandboxScoreTracker::LoadScoresXML(std::string &fname)
{
	ofXml XMLIn;
	if (!XMLIn.load(fname))
	{
		std::cout << "Could not read " << fname << std::endl;
		return false;
	}
	scores.clear();
	scoreImages.clear();
	scoreDates.clear();

	auto scoresNode = XMLIn.getChild("scores");
	if (!scoresNode)
	{
		return false;
	}

	for (auto& scoreNode : scoresNode.getChildren("score"))
	{
		auto valueNode = scoreNode.getChild("value");
		if (!valueNode)
		{
			continue;
		}
		int tsc = valueNode.getIntValue();
		std::string tI = scoreNode.getChild("image").getValue();
		std::string tD = scoreNode.getChild("date").getValue();

		scores.push_back(tsc);
		scoreImages.push_back(tI);
		scoreDates.push_back(tD);
	}

	if (scores.size() > 1)
	{
		std::vector<size_t> order(scores.size());
		std::iota(order.begin(), order.end(), 0);
		std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
			return scores[a] > scores[b];
		});
		std::vector<int> sortedScores;
		std::vector<std::string> sortedImages;
		std::vector<std::string> sortedDates;
		sortedScores.reserve(scores.size());
		sortedImages.reserve(scoreImages.size());
		sortedDates.reserve(scoreDates.size());
		for (size_t idx : order)
		{
			sortedScores.push_back(scores[idx]);
			sortedImages.push_back(std::move(scoreImages[idx]));
			sortedDates.push_back(std::move(scoreDates[idx]));
		}
		scores = std::move(sortedScores);
		scoreImages = std::move(sortedImages);
		scoreDates = std::move(sortedDates);
	}

	return true;
}

bool CSandboxScoreTracker::getHighScore(int &score, std::string &fname)
{
	if (scores.size() == 0)
		return false;

	score = scores[0];
	fname = scoreImages[0];
	return true;
}

void CSandboxScoreTracker::ResetHighScores(std::string fname)
{


	time_t t = time(0);   // get time now
	struct tm * now = localtime(&t);
	std::stringstream ss;

	ss << fname << "_Backup_"
		<< now->tm_mday << '-'
		<< (now->tm_mon + 1) << '-'
		<< (now->tm_year + 1900) << '-'
		<< now->tm_hour << '-'
		<< now->tm_min << '-'
		<< now->tm_sec
		<< ".txt";

	std::string orgname = fname + ".txt";

	std::rename(orgname.c_str(), ss.str().c_str());

	scoreImages.clear();
	scores.clear();
}

