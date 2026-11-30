#include <gtest/gtest.h>

#include <memory>
#include <string>

#include "rise_origin/rsc/rsc_world.h"
#include "rise_origin/utils/rs_exception.h"

using namespace rise;
using namespace rise::rsc;

/*****************************************************************
 * Test Summary:
 *
 * RSCVec<Base, Variant> is a vector of shared nodes whose types
 * are the alternatives of Variant. It checks the type of a node
 * that is put in, converts between a node and the variant, and
 * compares two elements as their own type.
 *
 * - Insertion
 *   A ref shares its node, a variant makes a new node, and a null
 *   ref or a type that is not listed is rejected
 *
 * - Conversion
 *   An element is copied into the variant alternative of its type
 *
 * - Copy
 *   A copy of the vector shares its nodes, and a slot is replaced
 *   in one vector only
 *
 * - Comparison
 *   Two vectors are equal when every pair of elements has the
 *   same type and is equal as that type
 *****************************************************************/

namespace {

using EntityVec = RSC_Base::RSCVec<RSC_EntityBase, RSC_EntityVariant>;
using EntityRef = RSC_Base::RSCRef<RSC_EntityBase>;

std::shared_ptr<RSC_FloorFlat> makeFloorFlat(const std::string &name, RFloat height) {
    auto floor = std::make_shared<RSC_FloorFlat>();
    floor->name = name;
    floor->height = height;
    return floor;
}

std::shared_ptr<RSC_FloorArray> makeFloorArray(const std::string &name) {
    auto floor = std::make_shared<RSC_FloorArray>();
    floor->name = name;
    return floor;
}

}  // namespace

/*****************************************************************
 * Test cases for insertion
 *
 * Test cases:
 * 1. A ref shares its node with the vector.
 * 2. A variant makes a new node with a copy of its alternative.
 * 3. A null ref is rejected by every method that puts a node in.
 * 4. A node of a type that is not listed is rejected.
 *****************************************************************/
TEST(RSCVecWithAllowedTest, PushBackRefSharesTheNode) {
    std::shared_ptr<RSC_FloorFlat> floor = makeFloorFlat("ground", 0.5);
    EntityVec entities;
    entities.push_back(EntityRef(floor));

    ASSERT_EQ(entities.size(), 1u);
    EXPECT_EQ(entities.ref(0).get(), floor.get());
    floor->height = 0.9;
    EXPECT_FLOAT_EQ(dynamic_cast<const RSC_FloorFlat &>(entities[0]).height, 0.9);
}

TEST(RSCVecWithAllowedTest, PushBackVariantMakesANewNode) {
    std::shared_ptr<RSC_FloorFlat> floor = makeFloorFlat("ground", 0.5);
    RSC_EntityVariant variant = *floor;
    EntityVec entities;
    entities.push_back(variant);

    ASSERT_EQ(entities.size(), 1u);
    EXPECT_NE(entities.ref(0).get(), floor.get());
    EXPECT_EQ(entities[0].name, "ground");
    floor->height = 0.9;
    EXPECT_FLOAT_EQ(dynamic_cast<const RSC_FloorFlat &>(entities[0]).height, 0.5);
}

TEST(RSCVecWithAllowedTest, RejectsANullRef) {
    EntityVec entities;
    EXPECT_THROW(entities.push_back(EntityRef()), RS_InvalidCharacterizationException);

    entities.push_back(EntityRef(makeFloorFlat("ground", 0.5)));
    EXPECT_THROW(entities.setRef(0, EntityRef()), RS_InvalidCharacterizationException);
    EXPECT_THROW(entities.insertRef(0, EntityRef()), RS_InvalidCharacterizationException);
    EXPECT_EQ(entities.size(), 1u);
}

TEST(RSCVecWithAllowedTest, RejectsATypeThatIsNotListed) {
    RSC_Base::RSCVec<RSC_EntityBase, RS_Variant<RSC_FloorFlat>> floors;
    floors.push_back(EntityRef(makeFloorFlat("ground", 0.5)));

    EntityRef array(makeFloorArray("hills"));
    EXPECT_THROW(floors.push_back(array), RS_InvalidCharacterizationException);
    EXPECT_THROW(floors.setRef(0, array), RS_InvalidCharacterizationException);
    EXPECT_THROW(floors.insertRef(0, array), RS_InvalidCharacterizationException);
    ASSERT_EQ(floors.size(), 1u);
    EXPECT_EQ(floors[0].name, "ground");
}

/*****************************************************************
 * Test cases for conversion
 *
 * Test cases:
 * 1. getVariant copies an element into the alternative of its type.
 * 2. getAlternativeIndex is the position of that alternative.
 *****************************************************************/
TEST(RSCVecWithAllowedTest, GetVariantCopiesTheElement) {
    EntityVec entities;
    entities.push_back(EntityRef(makeFloorFlat("ground", 0.5)));
    entities.push_back(EntityRef(makeFloorArray("hills")));

    RSC_EntityVariant ground = entities.getVariant(0);
    RSC_EntityVariant hills = entities.getVariant(1);
    ASSERT_TRUE(ground.is<RSC_FloorFlat>());
    ASSERT_TRUE(hills.is<RSC_FloorArray>());
    EXPECT_EQ(ground.as<RSC_FloorFlat>().name, "ground");
    EXPECT_EQ(hills.as<RSC_FloorArray>().name, "hills");

    ground.as<RSC_FloorFlat>().height = 0.9;
    EXPECT_FLOAT_EQ(dynamic_cast<const RSC_FloorFlat &>(entities[0]).height, 0.5);
}

TEST(RSCVecWithAllowedTest, GetAlternativeIndexIsThePositionInTheVariant) {
    EntityVec entities;
    entities.push_back(EntityRef(makeFloorFlat("ground", 0.5)));
    entities.push_back(EntityRef(makeFloorArray("hills")));

    EXPECT_EQ(entities.getAlternativeIndex(0), entities.getVariant(0).index());
    EXPECT_EQ(entities.getAlternativeIndex(1), entities.getVariant(1).index());
    EXPECT_NE(entities.getAlternativeIndex(0), entities.getAlternativeIndex(1));
}

/*****************************************************************
 * Test cases for copy
 *
 * Test cases:
 * 1. A copy of the vector references the same nodes.
 * 2. setRef replaces a slot in the vector it is called on only.
 *****************************************************************/
TEST(RSCVecWithAllowedTest, ACopySharesItsNodes) {
    EntityVec entities;
    entities.push_back(EntityRef(makeFloorFlat("ground", 0.5)));
    EntityVec copy = entities;

    EXPECT_EQ(copy.ref(0).get(), entities.ref(0).get());
    copy[0].name = "renamed";
    EXPECT_EQ(entities[0].name, "renamed");
}

TEST(RSCVecWithAllowedTest, SetRefReplacesASlotInOneVector) {
    std::shared_ptr<RSC_FloorFlat> floor = makeFloorFlat("ground", 0.5);
    EntityVec entities;
    entities.push_back(EntityRef(floor));
    EntityVec copy = entities;

    copy.setRef(0, EntityRef(makeFloorArray("hills")));
    EXPECT_EQ(copy[0].name, "hills");
    EXPECT_EQ(entities.ref(0).get(), floor.get());
    EXPECT_EQ(floor->name, "ground");
}

/*****************************************************************
 * Test cases for comparison
 *
 * Test cases:
 * 1. Equal elements in separate nodes compare equal.
 * 2. A field of the element's own type makes two vectors differ.
 * 3. Two elements of different types differ, with equal base fields.
 * 4. Two vectors of different sizes differ.
 * 5. Two worlds compare their entities the same way.
 *****************************************************************/
TEST(RSCVecWithAllowedTest, EqualElementsInSeparateNodesAreEqual) {
    EntityVec first;
    EntityVec second;
    first.push_back(EntityRef(makeFloorFlat("ground", 0.5)));
    second.push_back(EntityRef(makeFloorFlat("ground", 0.5)));

    EXPECT_NE(first.ref(0).get(), second.ref(0).get());
    EXPECT_TRUE(first == second);
    EXPECT_FALSE(first != second);
}

TEST(RSCVecWithAllowedTest, AFieldOfTheElementTypeMakesVectorsDiffer) {
    EntityVec first;
    EntityVec second;
    first.push_back(EntityRef(makeFloorFlat("ground", 0.5)));
    second.push_back(EntityRef(makeFloorFlat("ground", 0.9)));

    // The base class parts of the two elements are equal.
    EXPECT_TRUE(first[0] == second[0]);
    EXPECT_FALSE(first == second);
}

TEST(RSCVecWithAllowedTest, ElementsOfDifferentTypesDiffer) {
    EntityVec first;
    EntityVec second;
    first.push_back(EntityRef(makeFloorFlat("ground", 0)));
    second.push_back(EntityRef(makeFloorArray("ground")));

    EXPECT_TRUE(first[0] == second[0]);
    EXPECT_FALSE(first == second);
}

TEST(RSCVecWithAllowedTest, VectorsOfDifferentSizesDiffer) {
    EntityVec first;
    EntityVec second;
    first.push_back(EntityRef(makeFloorFlat("ground", 0.5)));

    EXPECT_FALSE(first == second);
}

TEST(RSCVecWithAllowedTest, WorldsCompareEntitiesAsTheirOwnType) {
    RSC_World first;
    RSC_World second;
    first.entities.push_back(EntityRef(makeFloorFlat("ground", 0.5)));
    second.entities.push_back(EntityRef(makeFloorFlat("ground", 0.5)));
    EXPECT_TRUE(first == second);

    dynamic_cast<RSC_FloorFlat &>(second.entities[0]).height = 0.9;
    EXPECT_FALSE(first == second);
}
