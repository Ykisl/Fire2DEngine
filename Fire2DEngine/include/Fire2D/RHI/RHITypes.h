#pragma once

// Агрегат-заголовок для обратной совместимости. Новый код может включать
// конкретные заголовки точечно (BlendState.h, DepthState.h, ...), а старый
// и обзорные include'ы получают всю поверхность RHI одной строкой.

#include "Fire2D/RHI/Color.h"
#include "Fire2D/RHI/Viewport.h"
#include "Fire2D/RHI/CompareOp.h"
#include "Fire2D/RHI/GraphicsAPI.h"
#include "Fire2D/RHI/ClearFlags.h"
#include "Fire2D/RHI/ShaderTypes.h"
#include "Fire2D/RHI/BufferTypes.h"
#include "Fire2D/RHI/VertexTypes.h"
#include "Fire2D/RHI/TextureTypes.h"
#include "Fire2D/RHI/BlendState.h"
#include "Fire2D/RHI/CullState.h"
#include "Fire2D/RHI/DepthState.h"
#include "Fire2D/RHI/StencilState.h"
#include "Fire2D/RHI/RenderState.h"
#include "Fire2D/RHI/PrimitiveType.h"
#include "Fire2D/RHI/PipelineTypes.h"
