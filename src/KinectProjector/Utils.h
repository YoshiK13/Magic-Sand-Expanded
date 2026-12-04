/***********************************************************************
Utils - Various spatial methods.
Copyright (c) 2016 Thomas Wolf

--- Adapted from ofxCSGUtils by lars berg:
https://github.com/larsberg/ofxCSG
Copyright (c) 2015 lars berg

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

#pragma once

#include "ofMain.h"
#include <algorithm>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>
#include <vector>

namespace ofxCSG
{
	//STATIC VARS
	inline constexpr float EPSILON = 1e-5f;
	inline constexpr float ONE_PLUS_EPSILON = EPSILON + 1.0f;
	inline constexpr float NEG_EPSILON = -EPSILON;

	inline void ensureParentDirectory(const std::string& path, bool relativeToData = true)
	{
		std::string resolved = relativeToData ? ofToDataPath(path, true) : path;
		std::string dir = ofFilePath::getEnclosingDirectory(resolved, false);
		if (!dir.empty() && !ofDirectory::doesDirectoryExist(dir, false))
		{
			ofDirectory::createDirectory(dir, false, true);
		}
	}

	inline bool saveXmlAtomic(ofXml& xml, const std::string& path, bool relativeToData = true)
	{
		std::string resolved = relativeToData ? ofToDataPath(path, true) : path;
		ensureParentDirectory(resolved, false);
		std::filesystem::path targetPath(resolved);
		std::filesystem::path tmpPath = targetPath;
		tmpPath += ".tmp";
		if (!xml.save(tmpPath.string()))
		{
			std::error_code rmEc;
			std::filesystem::remove(tmpPath, rmEc);
			return false;
		}
		std::error_code ec;
		std::filesystem::rename(tmpPath, targetPath, ec);
		if (ec)
		{
			std::error_code rmEc;
			std::filesystem::remove(targetPath, rmEc);
			ec.clear();
			std::filesystem::rename(tmpPath, targetPath, ec);
		}
		if (ec)
		{
			std::error_code rmEc;
			std::filesystem::remove(tmpPath, rmEc);
			return false;
		}
		return true;
	}

	inline std::tm localTimeSafe(std::time_t t)
	{
		std::tm tmOut{};
#ifdef _WIN32
		localtime_s(&tmOut, &t);
#else
		localtime_r(&t, &tmOut);
#endif
		return tmOut;
	}

	inline bool parseFloatList(const std::string& text, std::vector<float>& out)
	{
		out.clear();
		std::string normalized = text;
		for (char& ch : normalized)
		{
			if (ch == ',' || ch == ';')
			{
				ch = ' ';
			}
		}
		std::istringstream listStream(normalized);
		std::string token;
		while (listStream >> token)
		{
			std::istringstream tokStream(token);
			tokStream.imbue(std::locale::classic());
			float val = 0.0f;
			if (!(tokStream >> val) || !std::isfinite(val))
			{
				out.clear();
				return false;
			}
			tokStream >> std::ws;
			if (!tokStream.eof())
			{
				out.clear();
				return false;
			}
			out.push_back(val);
		}
		return !out.empty();
	}

	inline bool parseVec2(const std::string& text, ofVec2f& out)
	{
		std::vector<float> vals;
		if (!parseFloatList(text, vals) || vals.size() != 2)
		{
			return false;
		}
		out.set(vals[0], vals[1]);
		return true;
	}

	inline bool parseVec3(const std::string& text, ofVec3f& out)
	{
		std::vector<float> vals;
		if (!parseFloatList(text, vals) || vals.size() != 3)
		{
			return false;
		}
		out.set(vals[0], vals[1], vals[2]);
		return true;
	}

	inline bool parseVec4(const std::string& text, ofVec4f& out)
	{
		std::vector<float> vals;
		if (!parseFloatList(text, vals) || vals.size() != 4)
		{
			return false;
		}
		out.set(vals[0], vals[1], vals[2], vals[3]);
		return true;
	}

	// Parses both 4-value (x, y, w, h) and legacy 5-value (x, y, z, w, h) ofRectangle strings.
	// openFrameworks 0.12.1's operator>> expects 5 fields while operator<< writes 4, corrupting width/height.
	inline bool parseRectangle(const std::string& text, ofRectangle& out)
	{
		std::vector<float> vals;
		if (!parseFloatList(text, vals))
		{
			return false;
		}
		if (vals.size() == 4)
		{
			out = ofRectangle(vals[0], vals[1], vals[2], vals[3]);
			return true;
		}
		if (vals.size() == 5)
		{
			out = ofRectangle(vals[0], vals[1], vals[3], vals[4]);
			return true;
		}
		return false;
	}

	inline std::string formatDouble(double value, int precision = 15)
	{
		std::ostringstream ss;
		ss.imbue(std::locale::classic());
		ss << std::setprecision(precision) << value;
		return ss.str();
	}

	inline std::string formatFloat(float value, int precision = 9)
	{
		std::ostringstream ss;
		ss.imbue(std::locale::classic());
		ss << std::setprecision(precision) << value;
		return ss.str();
	}

	inline std::string formatVec2(const ofVec2f& v, int precision = 9)
	{
		std::ostringstream ss;
		ss.imbue(std::locale::classic());
		ss << std::setprecision(precision) << v.x << ", " << v.y;
		return ss.str();
	}

	inline std::string formatVec3(const ofVec3f& v, int precision = 9)
	{
		std::ostringstream ss;
		ss.imbue(std::locale::classic());
		ss << std::setprecision(precision) << v.x << ", " << v.y << ", " << v.z;
		return ss.str();
	}

	inline std::string formatVec4(const ofVec4f& v, int precision = 9)
	{
		std::ostringstream ss;
		ss.imbue(std::locale::classic());
		ss << std::setprecision(precision) << v.x << ", " << v.y << ", " << v.z << ", " << v.w;
		return ss.str();
	}

	inline std::string formatRectangle(const ofRectangle& r, int precision = 9)
	{
		std::ostringstream ss;
		ss.imbue(std::locale::classic());
		ss << std::setprecision(precision) << r.x << ", " << r.y << ", " << r.width << ", " << r.height;
		return ss.str();
	}
	
	enum Classification
	{
		UNDEFINED = 0,
		SPANNING = 1,
		FRONT = 2,
		BACK = 3,
		COPLANAR = 4
	};

	//INLINE METHODS
	template<class T>
	inline T lerp(T a, T b, float k)
	{
		return a + (b - a) * k;
	}
	
	template<class T>
	inline void appendVectors( vector<T>& a, vector<T>& b )
	{
		//a.reserve( a.size() + b.size() );
		a.insert( a.end(), b.begin(), b.end() );
	}
	
	inline ofVec3f normalFromPoints(ofVec3f p0, ofVec3f p1, ofVec3f p2)
	{
		return (p2 - p1).cross( p0 - p1).normalize();
	}
	
	inline float areaOfTriangle(ofVec3f p0, ofVec3f p1, ofVec3f p2)
	{
		return (p2 - p1).cross(p0 - p1).length() * .5;
	}
	
	inline float areaOfTriangleSquared(ofVec3f p0, ofVec3f p1, ofVec3f p2)
	{
		return (p2 - p1).cross(p0 - p1).lengthSquared() * 0.25f;
	}

	inline float signedDistanceToPlane(ofVec3f point, ofVec3f planePos, ofVec3f planeNormal)
	{
		float dist = planeNormal.dot(point - planePos);
		return dist;
	}
	
	//http://geomalgorithms.com/a04-_planes.html
	inline float distanceToPlane(ofVec3f point, ofVec3f planePos, ofVec3f planeNormal)
	{
		float sb, sn, sd;
		
		sn = -( planeNormal.dot(point - planePos) );
		sd = planeNormal.dot(planeNormal);
		if (sd < EPSILON)
		{
			return 0.0f;
		}
		sb = sn / sd;
		
		ofVec3f B = point + sb * planeNormal;
		
		return point.distance(B);
	}
	
	inline float distanceToPlaneSigned(ofVec3f point, ofVec3f planePos, ofVec3f planeNormal)
	{
		//assumes planeNormal is a unit vector
		return -( planeNormal.dot( point - planePos ) );
		//	return -( doubleDot( planeNormal, point - planePos ) );
	}
	
	inline Classification classifyPointWithPlane( ofVec3f point, ofVec3f planeNormal, float w )
	{
		float t = planeNormal.dot( point ) - w;
		return ( t < NEG_EPSILON ) ? BACK : (t > EPSILON) ? FRONT : SPANNING;
	}
	
	inline Classification classifyPointWithPlane( ofVec3f point, ofVec3f planePos, ofVec3f planeNormal)
	{
		auto d = distanceToPlaneSigned( point, planePos, planeNormal );
		
		if( d > EPSILON )	return BACK;
		else if( d < NEG_EPSILON )	return FRONT;
		
		return SPANNING;
	}
	
	//barycentric coords
	//http://www.blackpawn.com/texts/pointinpoly/
	inline bool getBaryCentricCoords(ofVec3f p, ofVec3f t0, ofVec3f t1, ofVec3f t2, float &u, float &v, float& w)
	{
		// Compute vectors
		ofVec3f v0 = t2 - t0;
		ofVec3f v1 = t1 - t0;
		ofVec3f v2 = p - t0;
		
		// Compute dot products
		float dot00 = v0.dot( v0 );
		float dot01 = v0.dot( v1 );
		float dot02 = v0.dot( v2 );
		float dot11 = v1.dot( v1 );
		float dot12 = v1.dot( v2 );
		
		float denom = (dot00 * dot11 - dot01 * dot01);
		
		if ( denom == 0 )
		{
			//TODO: what's the right thing to do here?
			u = v = w = 0;
			return false;
		}
		
		// Compute barycentric coordinates
		float invDenom = 1.f / denom;
		u = (dot11 * dot02 - dot01 * dot12) * invDenom;
		v = (dot00 * dot12 - dot01 * dot02) * invDenom;
		w = 1. - u - v;
		
		return true;
	}
	
	inline bool getBaryCentricCoords(ofVec3f p, ofVec3f t0, ofVec3f t1, ofVec3f t2, float &u, float &v)
	{
		float w;
		return getBaryCentricCoords(p, t0, t1, t2, u, v, w);
	}
    
    inline ofVec4f getPlaneEquation(ofVec3f basePlanePos, ofVec3f basePlaneNormal){
        float len = basePlaneNormal.length();
        if (len < EPSILON) {
            return ofVec4f(0.0f, 0.0f, 1.0f, -basePlanePos.z);
        }
        ofVec3f unitNormal = basePlaneNormal / len; // Normalized plane normal vector
        ofVec4f basePlaneEq(unitNormal.x, unitNormal.y, unitNormal.z, -unitNormal.dot(basePlanePos));
        return basePlaneEq;
    }
	
	inline ofVec3f closestPointOnLineSegment(ofVec3f p, ofVec3f l0, ofVec3f l1)
	{
		ofVec3f diff = p - l0;
		ofVec3f dir = l1 - l0;
		float denom = dir.dot( dir );
		if (denom < EPSILON)
		{
			return l0;
		}
		float u = diff.dot( dir ) / denom;
		
		if ( u < 0. )	return l0;
		else if( u > 1. )	return l1;
		
		return l0 + dir * u;
	}
	
	
	//http://paulbourke.net/geometry/pointlineplane/lineline.c
	inline bool LineLineIntersect( ofVec3f p1,ofVec3f p2,ofVec3f p3,ofVec3f p4, ofVec3f *pa = NULL, ofVec3f *pb = NULL )
	{
		ofVec3f p13, p43, p21;
		double d1343,d4321,d1321,d4343,d2121;
		double numer,denom;
		
		p13 = p1 - p3;
		p43 = p4 - p3;
		
		if (std::abs(p43.x) < EPSILON && std::abs(p43.y) < EPSILON && std::abs(p43.z) < EPSILON)	return false;
		
		p21 = p2 - p1;
		
		if (std::abs(p21.x) < EPSILON && std::abs(p21.y) < EPSILON && std::abs(p21.z) < EPSILON)	return false;
		
		d1343 = p13.x * p43.x + p13.y * p43.y + p13.z * p43.z;
		d4321 = p43.x * p21.x + p43.y * p21.y + p43.z * p21.z;
		d1321 = p13.x * p21.x + p13.y * p21.y + p13.z * p21.z;
		d4343 = p43.x * p43.x + p43.y * p43.y + p43.z * p43.z;
		d2121 = p21.x * p21.x + p21.y * p21.y + p21.z * p21.z;
		
		denom = d2121 * d4343 - d4321 * d4321;
		if (std::abs(denom) < EPSILON)	   return false;
		
		numer = d1343 * d4321 - d1321 * d4343;
		
		double mua = numer / denom;
		double mub = (d1343 + d4321 * mua) / d4343;
		
		if( pa != NULL)
		{
			*pa = p1 + mua * p21;
		}
		if( pb != NULL )
		{
			*pb = p3 + mub * p43;
		}
		
		return true;
	}
	
	inline float getLineSegmentUValue(ofVec3f l0, ofVec3f l1, ofVec3f p)
	{
		ofVec3f diff = p - l0;
		ofVec3f dir = l1 - l0;
		
		if(l0 == l1)
		{
			return 0;
		}
		
		return diff.dot( dir ) / dir.dot( dir );
	}
	
	inline bool isPointInLineSegment(ofVec3f l0, ofVec3f l1, ofVec3f p)
	{
		float u = getLineSegmentUValue( l0, l1, p );
		return  u >= NEG_EPSILON && u <= ONE_PLUS_EPSILON;
	}
	
	inline bool intersectLineSegments(ofVec3f a0, ofVec3f a1, ofVec3f b0, ofVec3f b1, ofVec3f* intersection=NULL)
	{
		ofVec3f p;
		if (!LineLineIntersect(a0, a1, b0, b1, &p))
		{
			return false;
		}
		if (isPointInLineSegment(a0, a1, p))
		{
			if (intersection != NULL)
			{
				*intersection = p;
			}
			return true;
		}
		return false;
	}
	
	inline bool splitLineSegmentWithPlane( ofVec3f l0, ofVec3f l1, ofVec3f planeNormal, float w, ofVec3f* intersection)
	{
		auto c0 = classifyPointWithPlane( l0, planeNormal, w);
		auto c1 = classifyPointWithPlane( l1, planeNormal, w);
		
		if( c0 != c1 )
		{
			float denom = planeNormal.dot( l1 - l0 );
			if (std::abs(denom) < EPSILON)
			{
				return false;
			}
			float k = (w - planeNormal.dot(l0)) / denom;
			
			*intersection = lerp( l0, l1, CLAMP(k, 0, 1) ); // the clamp fixed some errors where k > 1
			
			return true;
		}
		
		return false;
	}
	
	inline int intersectLineSegmentPlane(ofVec3f p0, ofVec3f p1, ofVec3f planePos, ofVec3f planeNormal, ofVec3f* intersection = NULL)
	{
		auto d0 = distanceToPlaneSigned( p0, planePos, planeNormal );
		auto d1 = distanceToPlaneSigned( p1, planePos, planeNormal );
		
		if( (d0 >= EPSILON && d1 >= EPSILON) || ( d0 <= NEG_EPSILON && d1 <= NEG_EPSILON ) )
//		if( (d0 > 0 && d1 > 0) || ( d0 < 0 && d1 < 0 ) )
		{
			//no intersection
			return 0;
		}
		if( std::abs(d0 - d1) < EPSILON )
		{
			//it's coplanar
			if( intersection != NULL )
			{
				*intersection = p0;
			}
			return 2;
		}
		
		//it's a hit
		if( intersection != NULL )
		{
			//lerp using the distance to plane values
			*intersection = lerp( p0, p1, d0 / (d0 - d1) );
		}
		return 1;
	}
	
	
	inline bool isPointInTriangle(ofVec3f p, ofVec3f a, ofVec3f b, ofVec3f c, ofVec3f normal )
	{
		if( fabs( distanceToPlaneSigned( p, a, normal ) ) > EPSILON )	return false;
		
		float u, v, w, epsilon = NEG_EPSILON; // 0; // EPSILON; //
		
		if( getBaryCentricCoords( p, a, b, c, u, v, w ) )
		{
			return u > epsilon && v > epsilon && w > epsilon;
		}
		
		return false;
	}
	
	inline bool isPointOnPlane( ofVec3f p, ofVec3f planeNormal, float w, float epsilon = EPSILON)
	{
		float t = planeNormal.dot(p) - w;
		return std::abs(t) <= epsilon;
	}
	
	inline bool isPointInTriangle(ofVec3f p, ofVec3f a, ofVec3f b, ofVec3f c, ofVec3f normal, float epsilon )
	{
		float u, v, w;
		
		if( getBaryCentricCoords( p, a, b, c, u, v, w ) )
		{
			return u > epsilon && v > epsilon && w > epsilon;
		}
		
		return false;
	}
	
	inline bool isPointInTriangle(ofVec3f p, ofVec3f a, ofVec3f b, ofVec3f c)
	{
		return isPointInTriangle( p, a, b, c, normalFromPoints(a, b, c) );
	}
	
	
	//derived from Akira-Hayasaka's ofxRayTriangleIntersection
	//	https://github.com/Akira-Hayasaka/ofxRayTriangleIntersection/blob/master/src/ofxRayTriangleIntersection.h
	//	assume ray direction is normalized
	inline bool intersectRayTriangle(ofVec3f rayOrigin, ofVec3f rayDir, ofVec3f t0, ofVec3f t1, ofVec3f t2, ofVec3f* intersection=NULL)
	{
		ofVec3f normal = (t2 - t1).cross( t0 - t1).normalize();
		float vn = rayDir.dot(normal);
		if (std::abs(vn) < EPSILON)
		{
			return false;
		}
		
		ofVec3f diff = rayOrigin - t0;
		float xpn = diff.dot(normal);
		float distance = -xpn / vn;
		
		if (distance < 0) return false; // behind ray origin. fail
		
		ofVec3f hitPos = rayDir * distance + rayOrigin;
		
		if(isPointInTriangle(hitPos, t0, t1, t2))
		{
			//it's a hit
			if(intersection!= NULL)
			{
				*intersection = hitPos;
			}
			return true;
		}
		
		//nada
		return false;
	}
    
    // Compute plane equation from point cloud
    inline ofVec4f plane_from_points(const ofVec3f* points, int n) {
        if (points == nullptr || n < 3){
            ofLogVerbose("GreatSand") << "At least three points required" << endl;
            return ofVec4f(0, 0, 0, 0);
        }
        
        double sx = 0.0, sy = 0.0, sz = 0.0;
        int validCount = 0;
        for (int i = 0; i < n; i++) {
            if (!std::isfinite(points[i].x) || !std::isfinite(points[i].y) || !std::isfinite(points[i].z)) {
                continue;
            }
            sx += static_cast<double>(points[i].x);
            sy += static_cast<double>(points[i].y);
            sz += static_cast<double>(points[i].z);
            ++validCount;
        }
        if (validCount < 3) {
            return ofVec4f(0, 0, 0, 0);
        }
        const double invN = 1.0 / static_cast<double>(validCount);
        const double cx = sx * invN;
        const double cy = sy * invN;
        const double cz = sz * invN;
        ofVec3f centroid(static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(cz));
        
        ofLogVerbose("GreatSand") << "Centroid coordinates : " << centroid << endl;

        // Calc full 3x3 covariance matrix in double precision, excluding symmetries:
        double xx = 0.0, xy = 0.0, xz = 0.0;
        double yy = 0.0, yz = 0.0, zz = 0.0;
        
        for (int i = 0; i < n; i++) {
            if (!std::isfinite(points[i].x) || !std::isfinite(points[i].y) || !std::isfinite(points[i].z)) {
                continue;
            }
            const double rx = static_cast<double>(points[i].x) - cx;
            const double ry = static_cast<double>(points[i].y) - cy;
            const double rz = static_cast<double>(points[i].z) - cz;
            xx += rx * rx;
            xy += rx * ry;
            xz += rx * rz;
            yy += ry * ry;
            yz += ry * rz;
            zz += rz * rz;
        }
        
        const double det_x = yy * zz - yz * yz;
        const double det_y = xx * zz - xz * xz;
        const double det_z = xx * yy - xy * xy;
        
        const double det_max = std::max(det_x, std::max(det_y, det_z));
        ofLogVerbose("GreatSand") << "det_max : " << det_max << endl;
        if (!std::isfinite(det_max) || det_max <= 1e-9) {
            ofLogVerbose("GreatSand") << "The points don't span a plane" << endl;
            return ofVec4f(0, 0, 0, 0);
        }
    
        // Pick path with best conditioning:
        double dx = 0.0, dy = 0.0, dz = 0.0;
        if (det_max == det_x) {
            ofLogVerbose("GreatSand") << "Plane oriented toward x" << endl;
            dx = 1.0;
            dy = (xz * yz - xy * zz) / det_x;
            dz = (xy * yz - xz * yy) / det_x;
        } else if (det_max == det_y) {
            ofLogVerbose("GreatSand") << "Plane oriented toward y" << endl;
            dx = (yz * xz - xy * zz) / det_y;
            dy = 1.0;
            dz = (xy * xz - yz * xx) / det_y;
        } else {
            ofLogVerbose("GreatSand") << "Plane oriented toward z" << endl;
            dx = (yz * xy - xz * yy) / det_z;
            dy = (xz * xy - yz * xx) / det_z;
            dz = 1.0;
        }
        if (!std::isfinite(dx) || !std::isfinite(dy) || !std::isfinite(dz)) {
            return ofVec4f(0, 0, 0, 0);
        }
        // Keep plane normal consistently oriented toward +Z (Kinect camera direction)
        if (dz < 0.0) {
            dx = -dx;
            dy = -dy;
            dz = -dz;
        }
        ofVec3f dir(static_cast<float>(dx), static_cast<float>(dy), static_cast<float>(dz));
        
        return getPlaneEquation(centroid, dir);
    }
}