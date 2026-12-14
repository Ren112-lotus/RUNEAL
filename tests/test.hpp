#pragma once
#include <runeal/runeal.hpp>
#include <cmath>
#include <iostream>
#include <stdexcept>

#define CHECK(test) do { if(!(test)) throw std::runtime_error(std::string(__FILE__)+":"+std::to_string(__LINE__)+": "+#test); } while(false)
#define THROWS(test) do { bool rejected=false; try { (void)(test); } catch(const std::exception&) { rejected=true; } CHECK(rejected); } while(false)

inline bool close(float a,float b,float eps=0.0001f) {return std::abs(a-b)<eps;}
inline bool close(runeal::vec3 a,runeal::vec3 b,float eps=0.0001f) {return glm::length(a-b)<eps;}
