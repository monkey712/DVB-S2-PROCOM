#pragma once

#include <adf.h>

void demap(adf::input_buffer<int16>& input, adf::output_buffer<int16>& output);
void deinterleave(adf::input_buffer<int16>& input, adf::output_buffer<int16>& output);
