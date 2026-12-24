#pragma once

#include "mtproto/details/mtproto_serialized_request.h"

namespace MTP {
class Instance;
} // namespace MTP

namespace VisualMod {

void DemoSend(
	not_null<MTP::Instance*> instance,
	mtpRequestId id,
	const MTP::details::SerializedRequest &request);
void DemoStart();

} // namespace VisualMod
