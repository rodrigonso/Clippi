#pragma once

#include "agent/permissions.h"
#include "agent/primitives.h"
#include "app/provider_registry.h"

struct ModelPermissionReviewerConfig {
  Provider ProviderImpl;
  Model ModelInfo;
  void* AuthUser;
  AgentResolveAuthFn ResolveAuth;
};

constexpr StrView PERMISSION_REVIEWER_DECISION_TOOL = SVL("permission_decision");

StrView PermissionReviewer_ModelId(const ProviderSpec* spec, StrView configured);

bool PermissionReviewer_IsRetiredModel(StrView model);

AgentPermissionReviewer ModelPermissionReviewer_Make(
    Arena* arena, const ModelPermissionReviewerConfig* config);

AgentPermissionReviewer PermissionReviewer_ForProvider(
    Arena* arena, StrView agentDirectory, const ProviderSpec* spec, StrView configured,
    Provider provider, void* authUser, AgentResolveAuthFn resolveAuth,
    StrView* outModelId);
