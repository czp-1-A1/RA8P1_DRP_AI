#include "sub_0000_tensors.h"

const TensorInfo sub_0000_tensors[] = {
  { "_split_1_command_stream", 1, 7520, "COMMAND_STREAM", 0xffffffff },
  { "_split_1_flash", 2, 1995824, "MODEL", 0xffffffff },
  { "_split_1_scratch", 3, 1966080, "ARENA", 0x0 },
  { "_split_1_scratch_fast", 4, 1966080, "FAST_SCRATCH", 0x0 },
  { "serving_default_image_0", 5, 196608, "INPUT_TENSOR", 0x100000 },
  { "StatefulPartitionedCall_1_0_70179", 0, 12, "OUTPUT_TENSOR", 0x0 },
};

const size_t sub_0000_tensors_count = sizeof(sub_0000_tensors) / sizeof(sub_0000_tensors[0]);

// Addresses for each input and output buffer inside of the arena
const uint32_t sub_0000_address_serving_default_image_0 = 0x100000;
const uint32_t sub_0000_address_StatefulPartitionedCall_1_0_70179 = 0x0;

