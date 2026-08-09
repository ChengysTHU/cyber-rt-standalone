/******************************************************************************
 * Copyright 2018 The Apollo Authors. All Rights Reserved.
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

#ifndef CYBER_TRANSPORT_DDS_BACKEND_FASTRTPS_UNDERLAY_MESSAGE_TYPE_H_
#define CYBER_TRANSPORT_DDS_BACKEND_FASTRTPS_UNDERLAY_MESSAGE_TYPE_H_

#include "cyber/transport/dds/backend/fastrtps/underlay_message.h"
#include "fastrtps/TopicDataType.h"
#if CYBERRT_FASTRTPS_MAJOR >= 2
#include "fastrtps/utils/md5.h"
#endif

namespace apollo {
namespace cyber {
namespace transport {

#if CYBERRT_FASTRTPS_MAJOR >= 2
// Fast DDS 2.x moved these types under eprosima::fastrtps::rtps.
using SerializedPayload_t = eprosima::fastrtps::rtps::SerializedPayload_t;
using InstanceHandle_t = eprosima::fastrtps::rtps::InstanceHandle_t;
using MD5 = ::MD5;
#endif

/*!
 * @brief This class represents the TopicDataType of the type UnderlayMessage
 * defined by the user in the IDL file.
 * @ingroup UNDERLAYMESSAGE
 */
class UnderlayMessageType : public eprosima::fastrtps::TopicDataType {
 public:
  using type = UnderlayMessage;

  UnderlayMessageType();
  virtual ~UnderlayMessageType();
  bool serialize(void* data, SerializedPayload_t* payload);
  bool deserialize(SerializedPayload_t* payload, void* data);
  std::function<uint32_t()> getSerializedSizeProvider(void* data);
  bool getKey(void* data, InstanceHandle_t* ihandle
#if CYBERRT_FASTRTPS_MAJOR >= 2
              , bool force_md5 = false
#endif
              );
  void* createData();
  void deleteData(void* data);
  MD5 m_md5;
  unsigned char* m_keyBuffer;
};

}  // namespace transport
}  // namespace cyber
}  // namespace apollo

#endif  // CYBER_TRANSPORT_DDS_BACKEND_FASTRTPS_UNDERLAY_MESSAGE_TYPE_H_
