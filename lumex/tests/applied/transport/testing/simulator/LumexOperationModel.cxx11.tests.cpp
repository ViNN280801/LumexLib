#include <algorithm>

#include <gtest/gtest.h>

#include "LumexSensor.hpp"
#include "LumexSimulatorTestTables.hpp"

namespace
{
using namespace lumex_sensor_test;
TEST (OperationModel, RejectsEventsAndUnavailableRevisions)
{
  auto const &lab
      = *index::protocol_index<lumex_tests::simulator_tables::lab_t> ();
  auto const compiled = tt::validate_operations (lab, 4, {});
  auto const &gaps = compiled.gaps;
  EXPECT_EQ (gaps.end (), std::find (gaps.begin (), gaps.end (), "NEWER"));
  EXPECT_NE (gaps.end (), std::find (gaps.begin (), gaps.end (), "LEGACY"));
  auto item = rules ().front ();
  item.row = "LEVEL";
  EXPECT_THROW (tt::validate_operations (lab, 4, { item }),
                std::invalid_argument);
  item.row = "NEWER";
  EXPECT_THROW (tt::validate_operations (lab, 4, { item }),
                std::invalid_argument);
}
TEST (OperationModel, MatchesIndexAndExports)
{
  auto const text = index::export_markdown (table ());
  auto entries = rules ();
  std::reverse (entries.begin (), entries.end ());
  for (unsigned revision : { 2u, 4u })
    {
      auto const compiled
          = tt::validate_operations (table (), revision, entries);
      ASSERT_EQ (3u, compiled.operations.size ());
      EXPECT_TRUE (compiled.gaps.empty ());
      std::size_t i = 0;
      for (auto const &row : table ().rows ())
        {
          EXPECT_EQ (&row, compiled.operations[i++].row);
          EXPECT_NE (std::string::npos, text.find (row.entry->identifier));
        }
      auto const &read = *compiled.at ("READ").row;
      ASSERT_EQ (3u, read.reply_count);
      EXPECT_STREQ ("unit", read.reply_fields[0].name);
      EXPECT_EQ (1u, read.reply_fields[1].info.binary_size);
      EXPECT_EQ (revision == 2 ? 2u : 3u,
                 compiled.at ("START").rule.steps.back ().latest_us);
      EXPECT_THROW (compiled.at ("RESET"), std::invalid_argument);
    }
  entries.pop_back ();
  EXPECT_EQ (std::vector<std::string>{ "VERSION" },
             tt::validate_operations (table (), 2, entries).gaps);
}
TEST (OperationModel, RejectsInvalidDescriptionsBeforeDispatch)
{
  for (int mutation = 0; mutation < 6; ++mutation)
    {
      auto list = rules ();
      auto &start = list.back ();
      switch (mutation)
        {
        case 0:
          start.row = "RESET";
          break;
        case 1:
          start.first_revision = 3;
          break;
        case 2:
          start.steps.pop_back ();
          break;
        case 3:
          start.steps[1] = start.steps.front ();
          break;
        case 4:
          start.steps.back ().earliest_us = 4;
          break;
        default:
          start.steps[1].earliest_us = 0;
          break;
        }
      try
        {
          (void)tt::validate_operations (table (), 4, list);
          FAIL () << "accepted mutation " << mutation;
        }
      catch (std::invalid_argument const &e)
        {
          std::string why = e.what ();
          EXPECT_NE (std::string::npos, why.find ("revision=4 row="));
          EXPECT_NE (std::string::npos, why.find ("state="));
        }
    }
}
}
