#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <uuid/uuid.h>
#include "instances.h"

char* genUUID(void) {
    uuid_t binuuid;
    uuid_generate_random(binuuid);
    char* uuid = (char*)malloc(UUID_STR_LEN);
    if (!uuid) return NULL;

#ifdef capitacuuid
    uuid_unparse_upper(binuuid, uuid);
#elif defined(lowercaseuuid)
    uuid_unparse_lower(binuuid, uuid);
#else
    uuid_unparse(binuuid, uuid);
#endif
    return uuid;
}

Relation createRelation(void) {
    Relation r = {0};
    r.childCapacity = 4;
    r.children = (Relation**)calloc(r.childCapacity, sizeof(Relation*));
    if (!r.children) {
        r.childCapacity = 0;
    }
    r.uuid = genUUID();
    return r;
}

Relation* createRelationHeap(enum GameEngineType type, void* object) {
    Relation* r = (Relation*)malloc(sizeof(Relation));
    if (!r) return NULL;
    *r = createRelation();
    r->selfTyping = type;
    r->object = object;
    return r;
}

bool ensureChildCapacity(Relation* parent, uint16_t minCapacity) {
    if (!parent) return false;
    if (minCapacity <= parent->childCapacity) return true;

    uint32_t newCap = parent->childCapacity ? (uint32_t)parent->childCapacity * 2 : 4;
    while (newCap < minCapacity) {
        newCap *= 2;
    }
    if (newCap > UINT16_MAX) {
        newCap = UINT16_MAX;
        if (minCapacity > newCap) return false;
    }

    Relation** temp = (Relation**)realloc(parent->children, sizeof(Relation*) * newCap);
    if (!temp) {
        puts("ERROR on realloc");
        return false;
    }

    for (uint32_t i = parent->childCapacity; i < newCap; i++) {
        temp[i] = NULL;
    }

    parent->children = temp;
    parent->childCapacity = (uint16_t)newCap;
    return true;
}

bool resizeChildren(Relation* parent, int by) {
    if (!parent) return false;
    int targetCount = (int)parent->childCount + by;
    if (targetCount < 0) return false;

    if (!ensureChildCapacity(parent, (uint16_t)targetCount)) {
        return false;
    }
    if ((uint16_t)targetCount < parent->childCount) {
        for (uint16_t i = (uint16_t)targetCount; i < parent->childCount; i++) {
            if (parent->children[i]) {
                parent->children[i]->parent = NULL;
                parent->children[i] = NULL;
            }
        }
    }
    parent->childCount = (uint16_t)targetCount;
    return true;
}

static bool isAncestor(const Relation* ancestor, const Relation* node) {
    for (const Relation* cur = node; cur != NULL; cur = cur->parent) {
        if (cur == ancestor) return true;
    }
    return false;
}

bool addChildRelation(Relation* parent, Relation* child) {
    if (!parent || !child || parent == child) return false;
    if (isAncestor(child, parent)) return false; // Prevent cycles

    if (child->parent == parent) return true;
    if (child->parent) {
        removeChildRelation(child->parent, child);
    }

    uint16_t idx = parent->childCount;
    if (!ensureChildCapacity(parent, (uint16_t)(idx + 1))) {
        return false;
    }

    child->parent = parent;
    parent->children[idx] = child;
    parent->childCount++;
    return true;
}

bool removeChildRelation(Relation* parent, Relation* child) {
    if (!parent || !child || !parent->children || parent->childCount == 0) {
        return false;
    }

    for (uint16_t i = 0; i < parent->childCount; i++) {
        Relation* entry = parent->children[i];
        if (entry == child) {
            for (uint16_t j = i; j + 1 < parent->childCount; j++) {
                parent->children[j] = parent->children[j + 1];
            }
            parent->childCount--;
            parent->children[parent->childCount] = NULL;
            child->parent = NULL;
            return true;
        }
    }
    return false;
}

bool setRelationParent(Relation* child, Relation* newParent) {
    if (!child) return false;
    if (child->parent == newParent) return true;

    if (!newParent) {
        if (child->parent) {
            return removeChildRelation(child->parent, child);
        }
        return true;
    }
    return addChildRelation(newParent, child);
}

void killChildren(Relation* parent) {
    if (!parent) return;
    for (uint16_t i = 0; i < parent->childCount; i++) {
        Relation* child = parent->children[i];
        if (!child) continue;
        child->parent = NULL;
        killChildren(child);
        free(child->uuid);
        free(child);
        parent->children[i] = NULL;
    }
    free(parent->children);
    parent->children = NULL;
    parent->childCount = 0;
    parent->childCapacity = 0;
}

void abandonParent(Relation* child) {
    if (!child || !child->parent) return;
    removeChildRelation(child->parent, child);
}