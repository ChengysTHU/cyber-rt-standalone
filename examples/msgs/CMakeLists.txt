# Example message library built with cyberrt_add_message_library (cyberidl).
# Demonstrates the full proto -> message lib -> monitor/recorder flow with
# real protobuf types (unlike RawMessage, these carry a proto_desc).
cyberrt_add_message_library(
  TARGET example_msgs
  PROTOS chat.proto track.proto
  PROTO_DIR proto
  VERSION 1.0.0)
