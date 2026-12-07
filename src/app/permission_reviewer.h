#pragma once

#include "agent/permissions.h"
#include "agent/primitives.h"
#include "llm/catalog.h"

struct ModelPermissionReviewerConfig {
  Provider ProviderImpl;
  Model ModelInfo;
  void* AuthUser;
  AgentResolveAuthFn ResolveAuth;
};

constexpr StrView PERMISSION_REVIEWER_DECISION_TOOL = SVL("permission_decision");

StrView PermissionReviewer_ModelId(const ProviderEntry* provider,
                                   StrView configured);

bool PermissionReviewer_IsRetiredModel(StrView model);

AgentPermissionReviewer ModelPermissionReviewer_Make(
    Arena* arena, const ModelPermissionReviewerConfig* config);

AgentPermissionReviewer PermissionReviewer_ForProvider(
    Arena* arena, const Catalog* catalog, const ProviderEntry* providerEntry,
    StrView configured, Provider provider, void* authUser,
    AgentResolveAuthFn resolveAuth, StrView* outModelId);
