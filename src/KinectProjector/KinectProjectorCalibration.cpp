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

ofxKinectProjectorToolkit::ofxKinectProjectorToolkit(ofVec2f sprojRes, ofVec2f skinectRes) {
	projRes = sprojRes;
	kinectRes = skinectRes;
    calibrated = false;
}

void ofxKinectProjectorToolkit::calibrate(vector<ofVec3f> pairsKinect,
                                          vector<ofVec2f> pairsProjector) {
    int nPairs = static_cast<int>(pairsKinect.size());
    if (nPairs < 6 || pairsKinect.size() != pairsProjector.size()) {
        ofLogError("ofxKinectProjectorToolkit") << "Insufficient or mismatched calibration point pairs: " << nPairs;
        return;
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
    cv::solve(A, yMat, xMat, cv::DECOMP_QR);
    for (int i = 0; i < 11; i++) {
        x[i] = xMat.at<double>(i, 0);
    }

    projMatrice = ofMatrix4x4(x[0], x[1], x[2], x[3],
                              x[4], x[5], x[6], x[7],
                              x[8], x[9], x[10], 1,
                              0, 0, 0, 1);
    calibrated = true;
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
    if (!xml.load(path))
        return false;
    auto root = xml.getChild("CALIBRATION");
    if (!root)
        return false;
    auto resNode = root.getChild("RESOLUTIONS");
    if (!resNode)
        return false;
    ofVec2f sprojRes = ofFromString<ofVec2f>(resNode.getChild("PROJECTOR").getValue());
    ofVec2f skinectRes = ofFromString<ofVec2f>(resNode.getChild("KINECT").getValue());
    if (sprojRes!=projRes || skinectRes!=kinectRes)
        return false;
    auto coeffNode = root.getChild("COEFFICIENTS");
    if (!coeffNode)
        return false;
    for (int i=0; i<11; i++) {
        x[i] = coeffNode.getChild("COEFF"+ofToString(i)).getDoubleValue();
    }
    projMatrice = ofMatrix4x4(x[0], x[1], x[2], x[3],
                              x[4], x[5], x[6], x[7],
                              x[8], x[9], x[10], 1,
                              0, 0, 0, 1);
    calibrated = true;
    return true;
}

bool ofxKinectProjectorToolkit::saveCalibration(string path){
    ofxCSG::ensureParentDirectory(path, true);
    ofXml xml;
    auto root = xml.appendChild("CALIBRATION");
    auto resNode = root.appendChild("RESOLUTIONS");
    resNode.appendChild("PROJECTOR").set(ofToString(projRes));
    resNode.appendChild("KINECT").set(ofToString(kinectRes));
    auto coeffNode = root.appendChild("COEFFICIENTS");
    for (int i=0; i<11; i++) {
        coeffNode.appendChild("COEFF"+ofToString(i)).set(x[i]);
    }
    bool ok = xml.save(path);
    if (!ok) {
        ofLogError("ofxKinectProjectorToolkit") << "Failed to save calibration to " << ofToDataPath(path, true);
    }
    return ok;
}


