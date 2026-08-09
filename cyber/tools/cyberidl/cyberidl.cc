/******************************************************************************
 * Copyright 2026 The CyberRT Authors. All Rights Reserved.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *****************************************************************************/

// cyberidl - CyberRT message tooling.
//
//   cyberidl check <set.desc.pb>...      consistency check across message
//                                        libraries in one build workspace
//   cyberidl gen [-I <dir>]... [-o <out>] <file.proto>...
//                                        protoc passthrough for one-off
//                                        generation (protoc must be on PATH)
//
// check: parses protoc --descriptor_set_out output of every message library
// in the workspace and reports duplicate fully-qualified type names.  Two
// definitions with the same name but different kind/layout fail the check
// (exit 1); byte-identical duplicates only warn, because linking both into
// one process is still an ODR hazard.

#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <ostream>
#include <string>
#include <vector>

#include "google/protobuf/descriptor.pb.h"

namespace {

void Usage(const char* prog, std::ostream& os = std::cout);
void CheckUsage(const char* prog);
void GenUsage(const char* prog);

struct TypeOccurrence {
  std::string kind;   // "message" | "enum" | "service"
  std::string layout;  // serialized DescriptorProto/EnumDescriptorProto/...
  std::string file;   // source descriptor set
};

std::map<std::string, std::vector<TypeOccurrence>> g_types;

std::string JoinName(const std::string& prefix, const std::string& name) {
  return prefix.empty() ? name : prefix + "." + name;
}

void AddMessage(const std::string& full_name,
                const google::protobuf::DescriptorProto& msg,
                const std::string& file) {
  g_types[full_name].push_back(
      {"message", msg.SerializeAsString(), file});
  for (const auto& nested : msg.nested_type()) {
    AddMessage(JoinName(full_name, nested.name()), nested, file);
  }
  for (const auto& e : msg.enum_type()) {
    g_types[JoinName(full_name, e.name())].push_back(
        {"enum", e.SerializeAsString(), file});
  }
}

void AddFile(const google::protobuf::FileDescriptorProto& file_desc,
             const std::string& file) {
  const std::string& pkg = file_desc.package();
  for (const auto& m : file_desc.message_type()) {
    AddMessage(JoinName(pkg, m.name()), m, file);
  }
  for (const auto& e : file_desc.enum_type()) {
    g_types[JoinName(pkg, e.name())].push_back(
        {"enum", e.SerializeAsString(), file});
  }
  for (const auto& s : file_desc.service()) {
    g_types[JoinName(pkg, s.name())].push_back(
        {"service", s.SerializeAsString(), file});
  }
}

int RunCheck(const std::vector<std::string>& files) {
  for (const auto& a : files) {
    if (a == "-h" || a == "--help") {
      CheckUsage("cyberidl");
      return 0;
    }
  }
  if (files.empty()) {
    std::cerr << "cyberidl: check requires at least one descriptor set "
                 "(.desc.pb)\n";
    CheckUsage("cyberidl");
    return 1;
  }

  for (const auto& path : files) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
      std::cerr << "cyberidl: cannot open " << path << "\n";
      return 1;
    }
    google::protobuf::FileDescriptorSet set;
    if (!set.ParseFromIstream(&in)) {
      std::cerr << "cyberidl: failed to parse descriptor set " << path
                << "\n";
      return 1;
    }
    for (const auto& file_desc : set.file()) {
      AddFile(file_desc, path);
    }
  }

  int errors = 0;
  for (const auto& entry : g_types) {
    const auto& occ = entry.second;
    if (occ.size() < 2) {
      continue;
    }
    bool same = true;
    for (const auto& other : occ) {
      if (other.kind != occ.front().kind ||
          other.layout != occ.front().layout) {
        same = false;
        break;
      }
    }
    if (same) {
      std::cerr << "cyberidl: WARNING duplicate identical definition of '"
                << entry.first << "' in " << occ.front().file;
      for (std::size_t i = 1; i < occ.size(); ++i) {
        std::cerr << ", " << occ[i].file;
      }
      std::cerr << "; consider sharing one message library\n";
    } else {
      std::cerr << "cyberidl: ERROR conflicting definitions of '"
                << entry.first << "' (different "
                << occ.front().kind << " layouts in " << occ.front().file;
      for (std::size_t i = 1; i < occ.size(); ++i) {
        std::cerr << ", " << occ[i].file;
      }
      std::cerr << ")\n";
      ++errors;
    }
  }

  if (errors > 0) {
    std::cerr << "cyberidl: " << errors
              << " conflicting type definition(s); refusing to build\n";
    return 1;
  }
  return 0;
}

int RunGen(const std::vector<std::string>& args) {
  for (const auto& a : args) {
    if (a == "-h" || a == "--help") {
      GenUsage("cyberidl");
      return 0;
    }
  }
  std::vector<std::string> inc;
  std::vector<std::string> files;
  std::string out = ".";
  for (std::size_t i = 0; i < args.size(); ++i) {
    if (args[i] == "-I") {
      if (i + 1 >= args.size()) {
        std::cerr << "cyberidl: gen: -I requires an argument\n";
        return 1;
      }
      inc.push_back("--proto_path=" + args[++i]);
    } else if (args[i] == "-o") {
      if (i + 1 >= args.size()) {
        std::cerr << "cyberidl: gen: -o requires an argument\n";
        return 1;
      }
      out = args[++i];
    } else {
      files.push_back(args[i]);
    }
  }
  if (files.empty()) {
    std::cerr << "cyberidl: gen: no .proto files given\n";
    GenUsage("cyberidl");
    return 1;
  }
  if (inc.empty()) {
    inc.push_back("--proto_path=.");
  }

  std::vector<char*> argv;
  argv.push_back(const_cast<char*>("protoc"));
  for (auto& a : inc) {
    argv.push_back(const_cast<char*>(a.c_str()));
  }
  std::string out_arg = "--cpp_out=" + out;
  argv.push_back(const_cast<char*>(out_arg.c_str()));
  for (auto& f : files) {
    argv.push_back(const_cast<char*>(f.c_str()));
  }
  argv.push_back(nullptr);

  execvp("protoc", argv.data());
  std::cerr << "cyberidl: failed to exec protoc (is it installed?)\n";
  return 1;
}

void Usage(const char* prog, std::ostream& os) {
  os
      << "cyberidl - CyberRT message type tooling\n"
      << "\n"
      << "Usage:\n"
      << "  " << prog << " <command> [options]\n"
      << "  " << prog << " (-h | --help | help)\n"
      << "\n"
      << "Commands:\n"
      << "  check <set.desc.pb>...\n"
      << "      Consistency check across message libraries in one build\n"
      << "      workspace.  Each cyberrt_add_message_library() library\n"
      << "      publishes its protoc --descriptor_set_out file; this\n"
      << "      command parses all of them and compares fully-qualified\n"
      << "      message/enum/service names:\n"
      << "        - same name, different layout/kind -> error (exit 1)\n"
      << "        - byte-identical duplicate -> warning only\n"
      << "      Run automatically by the cyberrt_msg_check build target.\n"
      << "\n"
      << "  gen [-I <proto_path>]... [-o <out_dir>] <file.proto>...\n"
      << "      protoc passthrough for one-off C++ generation (protoc must\n"
      << "      be on PATH): protoc --proto_path=<path> --cpp_out=<out> ...\n"
      << "\n"
      << "Run '" << prog << " <command> --help' for command details.\n";
}

void CheckUsage(const char* prog) {
  std::cout
      << "Usage: " << prog << " check <set.desc.pb>...\n"
      << "\n"
      << "Parses protoc --descriptor_set_out files of every message library\n"
      << "in the build workspace and reports duplicate fully-qualified\n"
      << "message/enum/service names:\n"
      << "  - different kind or layout for the same name -> error, exit 1\n"
      << "    (cyberrtMsgCheck.cmake refuses the build);\n"
      << "  - byte-identical duplicates -> warning only (ODR hazard, prefer\n"
      << "    sharing one message library).\n"
      << "\n"
      << "Options:\n"
      << "  -h, --help   show this help\n";
}

void GenUsage(const char* prog) {
  std::cout
      << "Usage: " << prog
      << " gen [-I <proto_path>]... [-o <out_dir>] <file.proto>...\n"
      << "\n"
      << "Thin wrapper around protoc for one-off C++ code generation:\n"
      << "  protoc --proto_path=<proto_path> --cpp_out=<out_dir> files\n"
      << "\n"
      << "Options:\n"
      << "  -I <proto_path>   proto include path (repeatable; default '.')\n"
      << "  -o <out_dir>      C++ output directory (default '.')\n"
      << "  -h, --help        show this help\n";
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    Usage(argv[0], std::cerr);
    return 1;
  }
  const std::string mode = argv[1];
  if (mode == "-h" || mode == "--help" || mode == "help") {
    Usage(argv[0]);
    return 0;
  }
  std::vector<std::string> args(argv + 2, argv + argc);
  if (mode == "check") {
    return RunCheck(args);
  }
  if (mode == "gen") {
    return RunGen(args);
  }
  std::cerr << "cyberidl: unknown mode '" << mode << "'\n";
  Usage(argv[0], std::cerr);
  return 1;
}
