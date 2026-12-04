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
#include <iomanip>
#include <iostream>
#include <fstream>
#include <numeric>
#include <sstream>
#include <time.h>
#include "ofMain.h"
#include "../KinectProjector/Utils.h"

CSandboxScoreTracker::CSandboxScoreTracker()
{
	wasHiScore = false;
}

CSandboxScoreTracker::~CSandboxScoreTracker()
{
}

std::string CSandboxScoreTracker::GetDateTimeString()
{
	const time_t t = time(0);
	const std::tm now = ofxCSG::localTimeSafe(t);
	std::stringstream ss;
	ss << std::setfill('0')
		<< std::setw(2) << now.tm_mday << '-'
		<< std::setw(2) << (now.tm_mon + 1) << '-'
		<< (now.tm_year + 1900) << '-'
		<< std::setw(2) << now.tm_hour << '-'
		<< std::setw(2) << now.tm_min << '-'
		<< std::setw(2) << now.tm_sec;
	return ss.str();
}


bool CSandboxScoreTracker::AddScore(int score, std::string &scoreImage)
{
	const bool hadScores = !scores.empty();
	const int prevBest = hadScores ? scores[0] : 0;
	wasHiScore = false;
	scores.push_back(score);
	scoreImages.push_back(scoreImage);
	std::string scDate = GetDateTimeString();
	scoreDates.push_back(scDate);

	// Insertion step keeping parallel vectors aligned (descending)
	int p = static_cast<int>(scores.size()) - 1;
	while (p > 0)
	{
		if (scores[p - 1] < score)
		{
			int ts = scores[p - 1];
			std::string tt = scoreImages[p - 1];
			std::string td = scoreDates[p - 1];
			scores[p - 1] = score;
			scoreImages[p - 1] = scoreImage;
			scoreDates[p - 1] = scDate;
			scores[p] = ts;
			scoreImages[p] = tt;
			scoreDates[p] = td;
			p--;
		}
		else
		{
			break;
		}
	}
	if (score > 0 && (!hadScores || score > prevBest))
		wasHiScore = true;

	constexpr size_t maxStoredScores = 500;
	if (scores.size() > maxStoredScores) {
		scores.resize(maxStoredScores);
		scoreImages.resize(maxStoredScores);
		scoreDates.resize(maxStoredScores);
	}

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
	if (idx < 0 || idx >= static_cast<int>(scores.size()))
		return 0;
	return scores[idx];
}

std::string CSandboxScoreTracker::getScoreImage(int idx)
{
	if (idx < 0 || idx >= static_cast<int>(scoreImages.size()))
		return "";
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
	bool ok = ofxCSG::saveXmlAtomic(XMLOut, fname, true);
	if (!ok)
	{
		ofLogError("CSandboxScoreTracker") << "Failed to save scores XML to " << ofToDataPath(fname, true);
	}
	return ok;
}

bool CSandboxScoreTracker::LoadScoresXML(std::string &fname)
{
	wasHiScore = false;
	ofXml XMLIn;
	if (!XMLIn.load(fname))
	{
		ofLogVerbose("CSandboxScoreTracker") << "Could not read " << fname;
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
	std::string resolved = ofToDataPath(fname, true);
	if (ofFile::doesFileExist(resolved, false))
	{
		std::string backupPath = resolved + "_Backup_" + GetDateTimeString() + ".xml";
		if (std::rename(resolved.c_str(), backupPath.c_str()) != 0)
		{
			ofLogWarning("CSandboxScoreTracker") << "ResetHighScores(): could not rename " << resolved;
		}
	}

	scoreImages.clear();
	scoreDates.clear();
	scores.clear();
	wasHiScore = false;
}

