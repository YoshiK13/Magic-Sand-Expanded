/***********************************************************************
KinectProjectorCalibration.cpp - KinectProjectorCalibration compute
the calibration of the kinect and projector.
Copyright (c) 2016 Thomas Wolf

--- Adapted from ofxKinectProjectorToolkit by Gene Kogan:
https://github.com/genekogan/ofxKinectProjectorToolkit
Copyright (c) 2014 Gene Kogan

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
with the Magic Sand; if not, write to the Free Software
Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA 02111-1307 USA
***********************************************************************/

#include "KinectProjectorCalibration.h"
#include "Utils.h"
#include <cmath>
#include <locale>
#include <sstream>

ofxKinectProjectorToolkit::ofxKinectProjectorToolkit(ofVec2f sprojRes, ofVec2f skinectRes) {
	projRes = sprojRes;
	kinectRes = skinectRes;
    calibrated = false;
}

bool ofxKinectProjectorToolkit::calibrate(const vector<ofVec3f>& pairsKinect,
                                          const vector<ofVec2f>& pairsProjector) {
    int nPairs = static_cast<int>(pairsKinect.size());
    if (nPairs < 6 || pairsKinect.size() != pairsProjector.size()) {
        ofLogError("ofxKinectProjectorToolkit") << "Insufficient or mismatched calibration point pairs: " << nPairs;
        return false;
    }
    for (int i = 0; i < nPairs; i++) {
        if (!std::isfinite(pairsKinect[i].x) || !std::isfinite(pairsKinect[i].y) || !std::isfinite(pairsKinect[i].z) ||
            !std::isfinite(pairsProjector[i].x) || !std::isfinite(pairsProjector[i].y)) {
            ofLogError("ofxKinectProjectorToolkit") << "Non-finite calibration pair at index " << i;
            return false;
        }
    }
    cv::Mat A = cv::Mat::zeros(nPairs * 2, 11, CV_64F);
    cv::Mat yMat = cv::Mat::zeros(nPairs * 2, 1, CV_64F);

    for (int i = 0; i < nPairs; i++) {
        A.at<double>(2 * i, 0) = pairsKinect[i].x;
        A.at<double>(2 * i, 1) = pairsKinect[i].y;
        A.at<double>(2 * i, 2) = pairsKinect[i].z;
        A.at<double>(2 * i, 3) = 1.0;
        A.at<double>(2 * i, 8) = -pairsKinect[i].x * pairsProjector[i].x;
        A.at<double>(2 * i, 9) = -pairsKinect[i].y * pairsProjector[i].x;
        A.at<double>(2 * i, 10) = -pairsKinect[i].z * pairsProjector[i].x;

        A.at<double>(2 * i + 1, 4) = pairsKinect[i].x;
        A.at<double>(2 * i + 1, 5) = pairsKinect[i].y;
        A.at<double>(2 * i + 1, 6) = pairsKinect[i].z;
        A.at<double>(2 * i + 1, 7) = 1.0;
        A.at<double>(2 * i + 1, 8) = -pairsKinect[i].x * pairsProjector[i].y;
        A.at<double>(2 * i + 1, 9) = -pairsKinect[i].y * pairsProjector[i].y;
        A.at<double>(2 * i + 1, 10) = -pairsKinect[i].z * pairsProjector[i].y;

        yMat.at<double>(2 * i, 0) = pairsProjector[i].x;
        yMat.at<double>(2 * i + 1, 0) = pairsProjector[i].y;
    }

    cv::Mat xMat;
    if (!cv::solve(A, yMat, xMat, cv::DECOMP_SVD) || xMat.rows != 11 || xMat.cols != 1) {
        ofLogError("ofxKinectProjectorToolkit") << "Calibration DLT solve failed (singular or degenerate system)";
        return false;
    }
    std::array<double, 11> solvedCoeffs{};
    for (int i = 0; i < 11; i++) {
        double val = xMat.at<double>(i, 0);
        if (!std::isfinite(val)) {
            ofLogError("ofxKinectProjectorToolkit") << "Calibration DLT produced non-finite coefficient at index " << i;
            return false;
        }
        solvedCoeffs[i] = val;
    }
    x = solvedCoeffs;

    projMatrice = ofMatrix4x4(x[0], x[1], x[2], x[3],
                              x[4], x[5], x[6], x[7],
                              x[8], x[9], x[10], 1,
                              0, 0, 0, 1);
    calibrated = true;
    return true;
}

ofMatrix4x4 ofxKinectProjectorToolkit::getProjectionMatrix() {
    return projMatrice;
}

ofVec2f ofxKinectProjectorToolkit::getProjectedPoint(ofVec3f worldPoint) {
    ofVec4f pts = ofVec4f(worldPoint);
    pts.w = 1;
    ofVec4f rst = projMatrice*(pts);
    if (std::abs(rst.z) < 1e-6f) {
        return ofVec2f(0.0f, 0.0f);
    }
    ofVec2f projectedPoint(rst.x/rst.z, rst.y/rst.z);
    return projectedPoint;
}

vector<double> ofxKinectProjectorToolkit::getCalibration()
{
    vector<double> coefficients;
    for (int i=0; i<11; i++) {
        coefficients.push_back(x[i]);
    }
    return coefficients;
}

bool ofxKinectProjectorToolkit::loadCalibration(string path){
    ofXml xml;
    if (!xml.load(path)) {
        ofLogWarning("ofxKinectProjectorToolkit") << "Could not load calibration XML: " << ofToDataPath(path, true);
        return false;
    }
    auto root = xml.getChild("CALIBRATION");
    if (!root) {
        ofLogWarning("ofxKinectProjectorToolkit") << "Missing CALIBRATION root element in " << path;
        return false;
    }
    auto resNode = root.getChild("RESOLUTIONS");
    if (!resNode) {
        ofLogWarning("ofxKinectProjectorToolkit") << "Missing RESOLUTIONS element in " << path;
        return false;
    }
    auto projNode = resNode.getChild("PROJECTOR");
    auto kinectNode = resNode.getChild("KINECT");
    ofVec2f sprojRes;
    ofVec2f skinectRes;
    if (!projNode || !kinectNode ||
        !ofxCSG::parseVec2(projNode.getValue(), sprojRes) ||
        !ofxCSG::parseVec2(kinectNode.getValue(), skinectRes)) {
        ofLogWarning("ofxKinectProjectorToolkit") << "Invalid RESOLUTIONS values in " << path;
        return false;
    }
    if (std::abs(sprojRes.x - projRes.x) > 0.5f || std::abs(sprojRes.y - projRes.y) > 0.5f ||
        std::abs(skinectRes.x - kinectRes.x) > 0.5f || std::abs(skinectRes.y - kinectRes.y) > 0.5f) {
        ofLogWarning("ofxKinectProjectorToolkit")
            << "Calibration resolution mismatch in " << path
            << " (saved projector=" << sprojRes << ", kinect=" << skinectRes
            << "; current projector=" << projRes << ", kinect=" << kinectRes << ")";
        return false;
    }
    auto coeffNode = root.getChild("COEFFICIENTS");
    if (!coeffNode) {
        ofLogWarning("ofxKinectProjectorToolkit") << "Missing COEFFICIENTS element in " << path;
        return false;
    }
    std::array<double, 11> loadedCoeffs{};
    for (int i = 0; i < 11; i++) {
        auto cNode = coeffNode.getChild("COEFF" + ofToString(i));
        if (!cNode) {
            ofLogWarning("ofxKinectProjectorToolkit") << "Missing COEFF" << i << " in " << path;
            return false;
        }
        std::istringstream ss(cNode.getValue());
        ss.imbue(std::locale::classic());
        double val = 0.0;
        if (!(ss >> val) || !std::isfinite(val)) {
            ofLogWarning("ofxKinectProjectorToolkit") << "Invalid COEFF" << i << " value in " << path;
            return false;
        }
        ss >> std::ws;
        if (!ss.eof()) {
            ofLogWarning("ofxKinectProjectorToolkit") << "Trailing characters in COEFF" << i << " in " << path;
            return false;
        }
        loadedCoeffs[i] = val;
    }
    x = loadedCoeffs;
    projMatrice = ofMatrix4x4(x[0], x[1], x[2], x[3],
                              x[4], x[5], x[6], x[7],
                              x[8], x[9], x[10], 1,
                              0, 0, 0, 1);
    calibrated = true;
    return true;
}

bool ofxKinectProjectorToolkit::saveCalibration(string path){
    if (!calibrated) {
        ofLogError("ofxKinectProjectorToolkit") << "Refusing to save uncalibrated projection matrix to " << path;
        return false;
    }
    for (int i = 0; i < 11; i++) {
        if (!std::isfinite(x[i])) {
            ofLogError("ofxKinectProjectorToolkit") << "Refusing to save non-finite calibration coefficient at index " << i;
            return false;
        }
    }
    ofxCSG::ensureParentDirectory(path, true);
    ofXml xml;
    auto root = xml.appendChild("CALIBRATION");
    auto resNode = root.appendChild("RESOLUTIONS");
    resNode.appendChild("PROJECTOR").set(ofxCSG::formatVec2(projRes));
    resNode.appendChild("KINECT").set(ofxCSG::formatVec2(kinectRes));
    auto coeffNode = root.appendChild("COEFFICIENTS");
    for (int i = 0; i < 11; i++) {
        coeffNode.appendChild("COEFF" + ofToString(i)).set(ofxCSG::formatDouble(x[i], 15));
    }
    bool ok = ofxCSG::saveXmlAtomic(xml, path, true);
    if (!ok) {
        ofLogError("ofxKinectProjectorToolkit") << "Failed to save calibration to " << ofToDataPath(path, true);
    }
    return ok;
}


