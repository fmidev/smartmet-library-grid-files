#include "ProductDefinition.h"
#include <macgyver/Exception.h>
#include <macgyver/DateTime.h>
#include <cstdint>
#include "Properties.h"
#include "../common/GeneralFunctions.h"
#include "definition/CategoricalSettings.h"
#include "definition/DerivedSettings.h"
#include "definition/EpsSettings.h"
#include "definition/HorizontalSettings.h"
#include "definition/ParameterSettings.h"
#include "definition/PercentileSettings.h"
#include "definition/PostprocSettings.h"
#include "definition/ProbabilitySettings.h"
#include "definition/RectangularClusterSettings.h"
#include "definition/StatisticalSettings.h"

namespace SmartMet
{
namespace T
{
class AttributeList;
}
}


namespace SmartMet
{
namespace GRIB2
{


/*! \brief The constructor of the class. */

ProductDefinition::ProductDefinition() = default;





/*! \brief The copy constructor of the class. */
/*
ProductDefinition::ProductDefinition(const ProductDefinition& other)
{
}
*/




/*! \brief The destructor of the class. */

ProductDefinition::~ProductDefinition() = default;





/*! \brief The method creates a new ProductDefinition instance of the current type. */

ProductDefinition* ProductDefinition::createProductDefinition() const
{
  throw Fmi::Exception(BCP,"Not implemented!");
}





/*! \brief The method is used for fetching a (Int64 ) value for the property according to the property id.

        \param propertyId  The (numeric) identifier of the requested property.
        \param value       The value of the requested property is returned in this parameter.
        \return            The method returns true if the value of the requested property was found.
*/

bool ProductDefinition::getProperty(uint propertyId,Int64& value)
{
  try
  {
    if (getProperty_ParameterSettings(propertyId,value))
      return true;

    if (getProperty_HorizontalSettings(propertyId,value))
      return true;

    if (getProperty_StatisticalSettings(propertyId,value))
      return true;

    if (getProperty_EpsSettings(propertyId,value))
      return true;

    if (getProperty_DerivedSettings(propertyId,value))
      return true;

    if (getProperty_RectangularClusterSettings(propertyId,value))
      return true;

    if (getProperty_ProbabilitySettings(propertyId,value))
      return true;

    if (getProperty_PercentileSettings(propertyId,value))
      return true;

    if (getProperty_CategoricalSettings(propertyId,value))
      return true;

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief The method collects the product definition properties into the given vector. */

void ProductDefinition::getProperties(T::PropertySettingVec& properties)
{
  try
  {
    getProperties_ParameterSettings(properties);
    getProperties_HorizontalSettings(properties);
    getProperties_StatisticalSettings(properties);
    getProperties_EpsSettings(properties);
    getProperties_DerivedSettings(properties);
    getProperties_RectangularClusterSettings(properties);
    getProperties_ProbabilitySettings(properties);
    getProperties_PercentileSettings(properties);
    getProperties_CategoricalSettings(properties);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method collects the parameter settings properties into the given vector. */

void ProductDefinition::getProperties_ParameterSettings(T::PropertySettingVec& properties)
{
  try
  {
    ParameterSettings *p = getParameter();
    if (p == nullptr)
      return;


    if (p->getParameterCategory())
      properties.emplace_back((uint)Property::ProductSection::ParameterSettings::ParameterCategory,*p->getParameterCategory());

    if (p->getParameterNumber())
      properties.emplace_back((uint)Property::ProductSection::ParameterSettings::ParameterNumber,*p->getParameterNumber());

    if (p->getTypeOfGeneratingProcess())
      properties.emplace_back((uint)Property::ProductSection::ParameterSettings::TypeOfGeneratingProcess,*p->getTypeOfGeneratingProcess());

    if (p->getBackgroundProcess())
      properties.emplace_back((uint)Property::ProductSection::ParameterSettings::BackgroundProcess,*p->getBackgroundProcess());

    if (p->getGeneratingProcessIdentifier())
      properties.emplace_back((uint)Property::ProductSection::ParameterSettings::GeneratingProcessIdentifier,*p->getGeneratingProcessIdentifier());

    if (p->getHoursAfterDataCutoff())
      properties.emplace_back((uint)Property::ProductSection::ParameterSettings::HoursAfterDataCutoff,*p->getHoursAfterDataCutoff());

    if (p->getMinutesAfterDataCutoff())
      properties.emplace_back((uint)Property::ProductSection::ParameterSettings::MinutesAfterDataCutoff,*p->getMinutesAfterDataCutoff());

    if (p->getIndicatorOfUnitOfTimeRange())
      properties.emplace_back((uint)Property::ProductSection::ParameterSettings::IndicatorOfUnitOfTimeRange,*p->getIndicatorOfUnitOfTimeRange());

    if (p->getForecastTime())
      properties.emplace_back((uint)Property::ProductSection::ParameterSettings::ForecastTime,*p->getForecastTime());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method collects the horizontal settings properties into the given vector. */

void ProductDefinition::getProperties_HorizontalSettings(T::PropertySettingVec& properties)
{
  try
  {
    HorizontalSettings *h = getHorizontal();
    if (h == nullptr)
      return;

    if (h->getTypeOfFirstFixedSurface())
      properties.emplace_back((uint)Property::ProductSection::HorizontalSettings::TypeOfFirstFixedSurface,*h->getTypeOfFirstFixedSurface());

    if (h->getScaleFactorOfFirstFixedSurface())
      properties.emplace_back((uint)Property::ProductSection::HorizontalSettings::ScaleFactorOfFirstFixedSurface,*h->getScaleFactorOfFirstFixedSurface());

    if (h->getScaledValueOfFirstFixedSurface())
      properties.emplace_back((uint)Property::ProductSection::HorizontalSettings::ScaledValueOfFirstFixedSurface,*h->getScaledValueOfFirstFixedSurface());

    if (h->getTypeOfSecondFixedSurface())
      properties.emplace_back((uint)Property::ProductSection::HorizontalSettings::TypeOfSecondFixedSurface,*h->getTypeOfSecondFixedSurface());

    if (h->getScaleFactorOfSecondFixedSurface())
      properties.emplace_back((uint)Property::ProductSection::HorizontalSettings::ScaleFactorOfSecondFixedSurface,*h->getScaleFactorOfSecondFixedSurface());

    if (h->getScaledValueOfSecondFixedSurface())
      properties.emplace_back((uint)Property::ProductSection::HorizontalSettings::ScaledValueOfSecondFixedSurface,*h->getScaledValueOfSecondFixedSurface());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method collects the statistical settings properties into the given vector. */

void ProductDefinition::getProperties_StatisticalSettings(T::PropertySettingVec& properties)
{
  try
  {
    StatisticalSettings *p = getStatistical();
    if (p == nullptr)
      return;

    if (p->getYearOfEndOfOverallTimeInterval())
      properties.emplace_back((uint)Property::ProductSection::StatisticalSettings::YearOfEndOfOverallTimeInterval,*p->getYearOfEndOfOverallTimeInterval());

    if (p->getMonthOfEndOfOverallTimeInterval())
      properties.emplace_back((uint)Property::ProductSection::StatisticalSettings::MonthOfEndOfOverallTimeInterval,*p->getMonthOfEndOfOverallTimeInterval());

    if (p->getDayOfEndOfOverallTimeInterval())
      properties.emplace_back((uint)Property::ProductSection::StatisticalSettings::DayOfEndOfOverallTimeInterval,*p->getDayOfEndOfOverallTimeInterval());

    if (p->getHourOfEndOfOverallTimeInterval())
      properties.emplace_back((uint)Property::ProductSection::StatisticalSettings::HourOfEndOfOverallTimeInterval,*p->getHourOfEndOfOverallTimeInterval());

    if (p->getMinuteOfEndOfOverallTimeInterval())
      properties.emplace_back((uint)Property::ProductSection::StatisticalSettings::MinuteOfEndOfOverallTimeInterval,*p->getMinuteOfEndOfOverallTimeInterval());

    if (p->getSecondOfEndOfOverallTimeInterval())
      properties.emplace_back((uint)Property::ProductSection::StatisticalSettings::SecondOfEndOfOverallTimeInterval,*p->getSecondOfEndOfOverallTimeInterval());

    if (p->getNumberOfTimeRange())
      properties.emplace_back((uint)Property::ProductSection::StatisticalSettings::NumberOfTimeRange,*p->getNumberOfTimeRange());

    if (p->getNumberOfMissingInStatisticalProcess())
      properties.emplace_back((uint)Property::ProductSection::StatisticalSettings::NumberOfMissingInStatisticalProcess,*p->getNumberOfMissingInStatisticalProcess());

    if (p->getTypeOfStatisticalProcessing())
      properties.emplace_back((uint)Property::ProductSection::StatisticalSettings::TypeOfStatisticalProcessing,*p->getTypeOfStatisticalProcessing());

    if (p->getTypeOfTimeIncrement())
      properties.emplace_back((uint)Property::ProductSection::StatisticalSettings::TypeOfTimeIncrement,*p->getTypeOfTimeIncrement());

    if (p->getIndicatorOfUnitForTimeRange())
      properties.emplace_back((uint)Property::ProductSection::StatisticalSettings::IndicatorOfUnitForTimeRange,*p->getIndicatorOfUnitForTimeRange());

    if (p->getLengthOfTimeRange())
      properties.emplace_back((uint)Property::ProductSection::StatisticalSettings::LengthOfTimeRange,*p->getLengthOfTimeRange());

    if (p->getIndicatorOfUnitForTimeIncrement())
      properties.emplace_back((uint)Property::ProductSection::StatisticalSettings::IndicatorOfUnitForTimeIncrement,*p->getIndicatorOfUnitForTimeIncrement());

    if (p->getTimeIncrement())
      properties.emplace_back((uint)Property::ProductSection::StatisticalSettings::TimeIncrement,*p->getTimeIncrement());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method collects the EPS settings properties into the given vector. */

void ProductDefinition::getProperties_EpsSettings(T::PropertySettingVec& properties)
{
  try
  {
    EpsSettings *p = getEps();
    if (p == nullptr)
      return;

    if (p->getTypeOfEnsembleForecast())
      properties.emplace_back((uint)Property::ProductSection::EpsSettings::TypeOfEnsembleForecast,*p->getTypeOfEnsembleForecast());

    if (p->getPerturbationNumber())
      properties.emplace_back((uint)Property::ProductSection::EpsSettings::PerturbationNumber,*p->getPerturbationNumber());

    if (p->getNumberOfForecastsInEnsemble())
      properties.emplace_back((uint)Property::ProductSection::EpsSettings::NumberOfForecastsInEnsemble,*p->getNumberOfForecastsInEnsemble());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method collects the derived settings properties into the given vector. */

void ProductDefinition::getProperties_DerivedSettings(T::PropertySettingVec& properties)
{
  try
  {
    DerivedSettings *p = getDerived();
    if (p == nullptr)
      return;

    if (p->getDerivedForecast())
      properties.emplace_back((uint)Property::ProductSection::DerivedSettings::DerivedForecast,*p->getDerivedForecast());

    if (p->getNumberOfForecastsInEnsemble())
      properties.emplace_back((uint)Property::ProductSection::DerivedSettings::NumberOfForecastsInEnsemble,*p->getNumberOfForecastsInEnsemble());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method collects the rectangular cluster settings properties into the given vector. */

void ProductDefinition::getProperties_RectangularClusterSettings(T::PropertySettingVec& properties)
{
  try
  {
    RectangularClusterSettings *p = getRectangularCluster();
    if (p == nullptr)
      return;

    if (p->getClusterIdentifier())
      properties.emplace_back((uint)Property::ProductSection::RectangularClusterSettings::ClusterIdentifier,*p->getClusterIdentifier());

    if (p->getNH())
      properties.emplace_back((uint)Property::ProductSection::RectangularClusterSettings::NH,*p->getNH());

    if (p->getNL())
      properties.emplace_back((uint)Property::ProductSection::RectangularClusterSettings::NL,*p->getNL());

    if (p->getTotalNumberOfClusters())
      properties.emplace_back((uint)Property::ProductSection::RectangularClusterSettings::TotalNumberOfClusters,*p->getTotalNumberOfClusters());

    if (p->getClusteringMethod())
      properties.emplace_back((uint)Property::ProductSection::RectangularClusterSettings::ClusteringMethod,*p->getClusteringMethod());

    if (p->getNorthernLatitudeOfClusterDomain())
      properties.emplace_back((uint)Property::ProductSection::RectangularClusterSettings::NorthernLatitudeOfClusterDomain,*p->getNorthernLatitudeOfClusterDomain());

    if (p->getSouthernLatitudeOfClusterDomain())
      properties.emplace_back((uint)Property::ProductSection::RectangularClusterSettings::SouthernLatitudeOfClusterDomain,*p->getSouthernLatitudeOfClusterDomain());

    if (p->getEasternLongitudeOfClusterDomain())
      properties.emplace_back((uint)Property::ProductSection::RectangularClusterSettings::EasternLongitudeOfClusterDomain,*p->getEasternLongitudeOfClusterDomain());

    if (p->getWesternLongitudeOfClusterDomain())
      properties.emplace_back((uint)Property::ProductSection::RectangularClusterSettings::WesternLongitudeOfClusterDomain,*p->getWesternLongitudeOfClusterDomain());

    if (p->getNumberOfForecastsInTheCluster())
      properties.emplace_back((uint)Property::ProductSection::RectangularClusterSettings::NumberOfForecastsInTheCluster,*p->getNumberOfForecastsInTheCluster());

    if (p->getScaleFactorOfStandardDeviation())
      properties.emplace_back((uint)Property::ProductSection::RectangularClusterSettings::ScaleFactorOfStandardDeviation,*p->getScaleFactorOfStandardDeviation());

    if (p->getScaledValueOfStandardDeviation())
      properties.emplace_back((uint)Property::ProductSection::RectangularClusterSettings::ScaledValueOfStandardDeviation,*p->getScaledValueOfStandardDeviation());

    if (p->getScaleFactorOfDistanceFromEnsembleMean())
      properties.emplace_back((uint)Property::ProductSection::RectangularClusterSettings::ScaleFactorOfDistanceFromEnsembleMean,*p->getScaleFactorOfDistanceFromEnsembleMean());

    if (p->getScaledValueOfDistanceFromEnsembleMean())
      properties.emplace_back((uint)Property::ProductSection::RectangularClusterSettings::ScaledValueOfDistanceFromEnsembleMean,*p->getScaledValueOfDistanceFromEnsembleMean());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method collects the probability settings properties into the given vector. */

void ProductDefinition::getProperties_ProbabilitySettings(T::PropertySettingVec& properties)
{
  try
  {
    ProbabilitySettings *p = getProbability();
    if (p == nullptr)
      return;

    if (p->getForecastProbabilityNumber())
      properties.emplace_back((uint)Property::ProductSection::ProbabilitySettings::ForecastProbabilityNumber,*p->getForecastProbabilityNumber());

    if (p->getTotalNumberOfForecastProbabilities())
      properties.emplace_back((uint)Property::ProductSection::ProbabilitySettings::TotalNumberOfForecastProbabilities,*p->getTotalNumberOfForecastProbabilities());

    if (p->getProbabilityType())
      properties.emplace_back((uint)Property::ProductSection::ProbabilitySettings::ProbabilityType,*p->getProbabilityType());

    if (p->getScaleFactorOfLowerLimit())
      properties.emplace_back((uint)Property::ProductSection::ProbabilitySettings::ScaleFactorOfLowerLimit,*p->getScaleFactorOfLowerLimit());

    if (p->getScaledValueOfLowerLimit())
      properties.emplace_back((uint)Property::ProductSection::ProbabilitySettings::ScaledValueOfLowerLimit,*p->getScaledValueOfLowerLimit());

    if (p->getScaleFactorOfUpperLimit())
      properties.emplace_back((uint)Property::ProductSection::ProbabilitySettings::ScaleFactorOfUpperLimit,*p->getScaleFactorOfUpperLimit());

    if (p->getScaledValueOfUpperLimit())
      properties.emplace_back((uint)Property::ProductSection::ProbabilitySettings::ScaledValueOfUpperLimit,*p->getScaledValueOfUpperLimit());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method collects the percentile settings properties into the given vector. */

void ProductDefinition::getProperties_PercentileSettings(T::PropertySettingVec& properties)
{
  try
  {
    PercentileSettings *p = getPercentile();
    if (p == nullptr)
      return;

    if (p->getPercentileValue())
      properties.emplace_back((uint)Property::ProductSection::PercentileSettings::PercentileValue,*p->getPercentileValue());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method collects the categorical settings properties into the given vector. */

void ProductDefinition::getProperties_CategoricalSettings(T::PropertySettingVec& properties)
{
  try
  {
    CategoricalSettings *p = getCategorical();
    if (p == nullptr)
      return;

    if (p->getNumberOfCategories())
      properties.emplace_back((uint)Property::ProductSection::CategoricalSettings::NumberOfCategories,*p->getNumberOfCategories());

    if (p->getCategoryType())
      properties.emplace_back((uint)Property::ProductSection::CategoricalSettings::CategoryType,*p->getCategoryType());

    if (p->getCodeFigure())
      properties.emplace_back((uint)Property::ProductSection::CategoricalSettings::CodeFigure,*p->getCodeFigure());

    if (p->getScaleFactorOfLowerLimit())
      properties.emplace_back((uint)Property::ProductSection::CategoricalSettings::ScaleFactorOfLowerLimit,*p->getScaleFactorOfLowerLimit());

    if (p->getScaledValueOfLowerLimit())
      properties.emplace_back((uint)Property::ProductSection::CategoricalSettings::ScaledValueOfLowerLimit,*p->getScaledValueOfLowerLimit());

    if (p->getScaleFactorOfUpperLimit())
      properties.emplace_back((uint)Property::ProductSection::CategoricalSettings::ScaleFactorOfUpperLimit,*p->getScaleFactorOfUpperLimit());

    if (p->getScaledValueOfUpperLimit())
      properties.emplace_back((uint)Property::ProductSection::CategoricalSettings::ScaledValueOfUpperLimit,*p->getScaledValueOfUpperLimit());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the Int64 value of the given parameter settings property. */

bool ProductDefinition::getProperty_ParameterSettings(uint propertyId,Int64& value)
{
  try
  {
    ParameterSettings *p = getParameter();
    if (p == nullptr)
      return false;

    switch (propertyId)
    {
      case Property::ProductSection::ParameterSettings::ParameterCategory:
        value = *p->getParameterCategory();
        return true;

      case Property::ProductSection::ParameterSettings::ParameterNumber:
        value = *p->getParameterNumber();
        return true;

      case Property::ProductSection::ParameterSettings::TypeOfGeneratingProcess:
        value = *p->getTypeOfGeneratingProcess();
        return true;

      case Property::ProductSection::ParameterSettings::BackgroundProcess:
        value = *p->getBackgroundProcess();
        return true;

      case Property::ProductSection::ParameterSettings::GeneratingProcessIdentifier:
        value = *p->getGeneratingProcessIdentifier();
        return true;

      case Property::ProductSection::ParameterSettings::HoursAfterDataCutoff:
        value = *p->getHoursAfterDataCutoff();
        return true;

      case Property::ProductSection::ParameterSettings::MinutesAfterDataCutoff:
        value = *p->getMinutesAfterDataCutoff();
        return true;

      case Property::ProductSection::ParameterSettings::IndicatorOfUnitOfTimeRange:
        value = *p->getIndicatorOfUnitOfTimeRange();
        return true;

      case Property::ProductSection::ParameterSettings::ForecastTime:
        value = *p->getForecastTime();
        return true;
      default:
        break;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the Int64 value of the given horizontal settings property. */

bool ProductDefinition::getProperty_HorizontalSettings(uint propertyId,Int64& value)
{
  try
  {
    HorizontalSettings *h = getHorizontal();
    if (h == nullptr)
      return false;

    switch (propertyId)
    {
      case Property::ProductSection::HorizontalSettings::TypeOfFirstFixedSurface:
        value = *h->getTypeOfFirstFixedSurface();
        return true;

      case Property::ProductSection::HorizontalSettings::ScaleFactorOfFirstFixedSurface:
        value = *h->getScaleFactorOfFirstFixedSurface();
        return true;

      case Property::ProductSection::HorizontalSettings::ScaledValueOfFirstFixedSurface:
        value = *h->getScaledValueOfFirstFixedSurface();
        return true;

      case Property::ProductSection::HorizontalSettings::TypeOfSecondFixedSurface:
        value = *h->getTypeOfSecondFixedSurface();
        return true;

      case Property::ProductSection::HorizontalSettings::ScaleFactorOfSecondFixedSurface:
        value = *h->getScaleFactorOfSecondFixedSurface();
        return true;

      case Property::ProductSection::HorizontalSettings::ScaledValueOfSecondFixedSurface:
        value = *h->getScaledValueOfSecondFixedSurface();
        return true;
      default:
        break;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the Int64 value of the given statistical settings property. */

bool ProductDefinition::getProperty_StatisticalSettings(uint propertyId,Int64& value)
{
  try
  {
    StatisticalSettings *p = getStatistical();
    if (p == nullptr)
      return false;

    switch (propertyId)
    {
      case Property::ProductSection::StatisticalSettings::YearOfEndOfOverallTimeInterval:
        value = *p->getYearOfEndOfOverallTimeInterval();
        return true;

      case Property::ProductSection::StatisticalSettings::MonthOfEndOfOverallTimeInterval:
        value = *p->getMonthOfEndOfOverallTimeInterval();
        return true;

      case Property::ProductSection::StatisticalSettings::DayOfEndOfOverallTimeInterval:
        value = *p->getDayOfEndOfOverallTimeInterval();
        return true;

      case Property::ProductSection::StatisticalSettings::HourOfEndOfOverallTimeInterval:
        value = *p->getHourOfEndOfOverallTimeInterval();
        return true;

      case Property::ProductSection::StatisticalSettings::MinuteOfEndOfOverallTimeInterval:
        value = *p->getMinuteOfEndOfOverallTimeInterval();
        return true;

      case Property::ProductSection::StatisticalSettings::SecondOfEndOfOverallTimeInterval:
        value = *p->getSecondOfEndOfOverallTimeInterval();
        return true;

      case Property::ProductSection::StatisticalSettings::NumberOfTimeRange:
        value = *p->getNumberOfTimeRange();
        return true;

      case Property::ProductSection::StatisticalSettings::NumberOfMissingInStatisticalProcess:
        value = *p->getNumberOfMissingInStatisticalProcess();
        return true;

      case Property::ProductSection::StatisticalSettings::TypeOfStatisticalProcessing:
        value = *p->getTypeOfStatisticalProcessing();
        return true;

      case Property::ProductSection::StatisticalSettings::TypeOfTimeIncrement:
        value = *p->getTypeOfTimeIncrement();
        return true;

      case Property::ProductSection::StatisticalSettings::IndicatorOfUnitForTimeRange:
        value = *p->getIndicatorOfUnitForTimeRange();
        return true;

      case Property::ProductSection::StatisticalSettings::LengthOfTimeRange:
        value = *p->getLengthOfTimeRange();
        return true;

      case Property::ProductSection::StatisticalSettings::IndicatorOfUnitForTimeIncrement:
        value = *p->getIndicatorOfUnitForTimeIncrement();
        return true;

      case Property::ProductSection::StatisticalSettings::TimeIncrement:
        value = *p->getTimeIncrement();
        return true;
      default:
        break;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the Int64 value of the given EPS settings property. */

bool ProductDefinition::getProperty_EpsSettings(uint propertyId,Int64& value)
{
  try
  {
    EpsSettings *p = getEps();
    if (p == nullptr)
      return false;

    switch (propertyId)
    {
      case Property::ProductSection::EpsSettings::TypeOfEnsembleForecast:
        value = *p->getTypeOfEnsembleForecast();
        return true;

      case Property::ProductSection::EpsSettings::PerturbationNumber:
        value = *p->getPerturbationNumber();
        return true;

      case Property::ProductSection::EpsSettings::NumberOfForecastsInEnsemble:
        value = *p->getNumberOfForecastsInEnsemble();
        return true;
      default:
        break;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the Int64 value of the given derived settings property. */

bool ProductDefinition::getProperty_DerivedSettings(uint propertyId,Int64& value)
{
  try
  {
    DerivedSettings *p = getDerived();
    if (p == nullptr)
      return false;

    switch (propertyId)
    {
      case Property::ProductSection::DerivedSettings::DerivedForecast:
        value = *p->getDerivedForecast();
        return true;

      case Property::ProductSection::DerivedSettings::NumberOfForecastsInEnsemble:
        value = *p->getNumberOfForecastsInEnsemble();
        return true;
      default:
        break;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the Int64 value of the given rectangular cluster settings property. */

bool ProductDefinition::getProperty_RectangularClusterSettings(uint propertyId,Int64& value)
{
  try
  {
    RectangularClusterSettings *p = getRectangularCluster();
    if (p == nullptr)
      return false;

    switch (propertyId)
    {
      case Property::ProductSection::RectangularClusterSettings::ClusterIdentifier:
        value = *p->getClusterIdentifier();
        return true;

      case Property::ProductSection::RectangularClusterSettings::NH:
        value = *p->getNH();
        return true;

      case Property::ProductSection::RectangularClusterSettings::NL:
        value = *p->getNL();
        return true;

      case Property::ProductSection::RectangularClusterSettings::TotalNumberOfClusters:
        value = *p->getTotalNumberOfClusters();
        return true;

      case Property::ProductSection::RectangularClusterSettings::ClusteringMethod:
        value = *p->getClusteringMethod();
        return true;

      case Property::ProductSection::RectangularClusterSettings::NorthernLatitudeOfClusterDomain:
        value = *p->getNorthernLatitudeOfClusterDomain();
        return true;

      case Property::ProductSection::RectangularClusterSettings::SouthernLatitudeOfClusterDomain:
        value = *p->getSouthernLatitudeOfClusterDomain();
        return true;

      case Property::ProductSection::RectangularClusterSettings::EasternLongitudeOfClusterDomain:
        value = *p->getEasternLongitudeOfClusterDomain();
        return true;

      case Property::ProductSection::RectangularClusterSettings::WesternLongitudeOfClusterDomain:
        value = *p->getWesternLongitudeOfClusterDomain();
        return true;

      case Property::ProductSection::RectangularClusterSettings::NumberOfForecastsInTheCluster:
        value = *p->getNumberOfForecastsInTheCluster();
        return true;

      case Property::ProductSection::RectangularClusterSettings::ScaleFactorOfStandardDeviation:
        value = *p->getScaleFactorOfStandardDeviation();
        return true;

      case Property::ProductSection::RectangularClusterSettings::ScaledValueOfStandardDeviation:
        value = *p->getScaledValueOfStandardDeviation();
        return true;

      case Property::ProductSection::RectangularClusterSettings::ScaleFactorOfDistanceFromEnsembleMean:
        value = *p->getScaleFactorOfDistanceFromEnsembleMean();
        return true;

      case Property::ProductSection::RectangularClusterSettings::ScaledValueOfDistanceFromEnsembleMean:
        value = *p->getScaledValueOfDistanceFromEnsembleMean();
        return true;
      default:
        break;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the Int64 value of the given probability settings property. */

bool ProductDefinition::getProperty_ProbabilitySettings(uint propertyId,Int64& value)
{
  try
  {
    ProbabilitySettings *p = getProbability();
    if (p == nullptr)
      return false;

    switch (propertyId)
    {
      case Property::ProductSection::ProbabilitySettings::ForecastProbabilityNumber:
        value = *p->getForecastProbabilityNumber();
        return true;

      case Property::ProductSection::ProbabilitySettings::TotalNumberOfForecastProbabilities:
        value = *p->getTotalNumberOfForecastProbabilities();
        return true;

      case Property::ProductSection::ProbabilitySettings::ProbabilityType:
        value = *p->getProbabilityType();
        return true;

      case Property::ProductSection::ProbabilitySettings::ScaleFactorOfLowerLimit:
        value = *p->getScaleFactorOfLowerLimit();
        return true;

      case Property::ProductSection::ProbabilitySettings::ScaledValueOfLowerLimit:
        value = *p->getScaledValueOfLowerLimit();
        return true;

      case Property::ProductSection::ProbabilitySettings::ScaleFactorOfUpperLimit:
        value = *p->getScaleFactorOfUpperLimit();
        return true;

      case Property::ProductSection::ProbabilitySettings::ScaledValueOfUpperLimit:
        value = *p->getScaledValueOfUpperLimit();
        return true;
      default:
        break;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the Int64 value of the given percentile settings property. */

bool ProductDefinition::getProperty_PercentileSettings(uint propertyId,Int64& value)
{
  try
  {
    PercentileSettings *p = getPercentile();
    if (p == nullptr)
      return false;

    switch (propertyId)
    {
      case Property::ProductSection::PercentileSettings::PercentileValue:
        value = *p->getPercentileValue();
        return true;
      default:
        break;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the Int64 value of the given categorical settings property. */

bool ProductDefinition::getProperty_CategoricalSettings(uint propertyId,Int64& value)
{
  try
  {
    CategoricalSettings *p = getCategorical();
    if (p == nullptr)
      return false;

    switch (propertyId)
    {
      case Property::ProductSection::CategoricalSettings::NumberOfCategories:
        value = *p->getNumberOfCategories();
        return true;

      case Property::ProductSection::CategoricalSettings::CategoryType:
        value = *p->getCategoryType();
        return true;

      case Property::ProductSection::CategoricalSettings::CodeFigure:
        value = *p->getCodeFigure();
        return true;

      case Property::ProductSection::CategoricalSettings::ScaleFactorOfLowerLimit:
        value = *p->getScaleFactorOfLowerLimit();
        return true;

      case Property::ProductSection::CategoricalSettings::ScaledValueOfLowerLimit:
        value = *p->getScaledValueOfLowerLimit();
        return true;

      case Property::ProductSection::CategoricalSettings::ScaleFactorOfUpperLimit:
        value = *p->getScaleFactorOfUpperLimit();
        return true;

      case Property::ProductSection::CategoricalSettings::ScaledValueOfUpperLimit:
        value = *p->getScaledValueOfUpperLimit();
        return true;
      default:
        break;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method is used for setting a (Int64) value for the property according to the property id.

        \param propertyId  The (numeric) identifier of the requested property.
        \param value       The value of the property to be set.
        \return            The method returns true if the value of the requested property was set.
*/

bool ProductDefinition::setProperty(uint propertyId,Int64 value)
{
  try
  {
    if (setProperty_ParameterSettings(propertyId,value))
      return true;

    if (setProperty_HorizontalSettings(propertyId,value))
      return true;

    if (setProperty_StatisticalSettings(propertyId,value))
      return true;

    if (setProperty_EpsSettings(propertyId,value))
      return true;

    if (setProperty_DerivedSettings(propertyId,value))
      return true;

    if (setProperty_RectangularClusterSettings(propertyId,value))
      return true;

    if (setProperty_ProbabilitySettings(propertyId,value))
      return true;

    if (setProperty_PercentileSettings(propertyId,value))
      return true;

    if (setProperty_CategoricalSettings(propertyId,value))
      return true;

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the Int64 value of the given parameter settings property. */

bool ProductDefinition::setProperty_ParameterSettings(uint propertyId,Int64 value)
{
  try
  {
    ParameterSettings *p = getParameter();
    if (p == nullptr)
      return false;

    switch (propertyId)
    {
      case Property::ProductSection::ParameterSettings::ParameterCategory:
        p->setParameterCategory(value);
        return true;

      case Property::ProductSection::ParameterSettings::ParameterNumber:
        p->setParameterNumber(value);
        return true;

      case Property::ProductSection::ParameterSettings::TypeOfGeneratingProcess:
        p->setTypeOfGeneratingProcess(value);
        return true;

      case Property::ProductSection::ParameterSettings::BackgroundProcess:
        p->setBackgroundProcess(value);
        return true;

      case Property::ProductSection::ParameterSettings::GeneratingProcessIdentifier:
        p->setGeneratingProcessIdentifier(value);
        return true;

      case Property::ProductSection::ParameterSettings::HoursAfterDataCutoff:
        p->setHoursAfterDataCutoff(value);
        return true;

      case Property::ProductSection::ParameterSettings::MinutesAfterDataCutoff:
        p->setMinutesAfterDataCutoff(value);
        return true;

      case Property::ProductSection::ParameterSettings::IndicatorOfUnitOfTimeRange:
        p->setIndicatorOfUnitOfTimeRange(value);
        return true;

      case Property::ProductSection::ParameterSettings::ForecastTime:
        p->setForecastTime(value);
        return true;
      default:
        break;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the Int64 value of the given horizontal settings property. */

bool ProductDefinition::setProperty_HorizontalSettings(uint propertyId,Int64 value)
{
  try
  {
    HorizontalSettings *h = getHorizontal();
    if (h == nullptr)
      return false;

    switch (propertyId)
    {
      case Property::ProductSection::HorizontalSettings::TypeOfFirstFixedSurface:
        h->setTypeOfFirstFixedSurface(value);
        return true;

      case Property::ProductSection::HorizontalSettings::ScaleFactorOfFirstFixedSurface:
        h->setScaleFactorOfFirstFixedSurface(value);
        return true;

      case Property::ProductSection::HorizontalSettings::ScaledValueOfFirstFixedSurface:
        h->setScaledValueOfFirstFixedSurface(value);
        return true;

      case Property::ProductSection::HorizontalSettings::TypeOfSecondFixedSurface:
        h->setTypeOfSecondFixedSurface(value);
        return true;

      case Property::ProductSection::HorizontalSettings::ScaleFactorOfSecondFixedSurface:
        h->setScaleFactorOfSecondFixedSurface(value);
        return true;

      case Property::ProductSection::HorizontalSettings::ScaledValueOfSecondFixedSurface:
        h->setScaledValueOfSecondFixedSurface(value);
        return true;
      default:
        break;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the Int64 value of the given statistical settings property. */

bool ProductDefinition::setProperty_StatisticalSettings(uint propertyId,Int64 value)
{
  try
  {
    StatisticalSettings *p = getStatistical();
    if (p == nullptr)
      return false;

    switch (propertyId)
    {
      case Property::ProductSection::StatisticalSettings::YearOfEndOfOverallTimeInterval:
        p->setYearOfEndOfOverallTimeInterval(value);
        return true;

      case Property::ProductSection::StatisticalSettings::MonthOfEndOfOverallTimeInterval:
        p->setMonthOfEndOfOverallTimeInterval(value);
        return true;

      case Property::ProductSection::StatisticalSettings::DayOfEndOfOverallTimeInterval:
        p->setDayOfEndOfOverallTimeInterval(value);
        return true;

      case Property::ProductSection::StatisticalSettings::HourOfEndOfOverallTimeInterval:
        p->setHourOfEndOfOverallTimeInterval(value);
        return true;

      case Property::ProductSection::StatisticalSettings::MinuteOfEndOfOverallTimeInterval:
        p->setMinuteOfEndOfOverallTimeInterval(value);
        return true;

      case Property::ProductSection::StatisticalSettings::SecondOfEndOfOverallTimeInterval:
        p->setSecondOfEndOfOverallTimeInterval(value);
        return true;

      case Property::ProductSection::StatisticalSettings::NumberOfTimeRange:
        p->setNumberOfTimeRange(value);
        return true;

      case Property::ProductSection::StatisticalSettings::NumberOfMissingInStatisticalProcess:
        p->setNumberOfMissingInStatisticalProcess(value);
        return true;

      case Property::ProductSection::StatisticalSettings::TypeOfStatisticalProcessing:
        p->setTypeOfStatisticalProcessing(value);
        return true;

      case Property::ProductSection::StatisticalSettings::TypeOfTimeIncrement:
        p->setTypeOfTimeIncrement(value);
        return true;

      case Property::ProductSection::StatisticalSettings::IndicatorOfUnitForTimeRange:
        p->setIndicatorOfUnitForTimeRange(value);
        return true;

      case Property::ProductSection::StatisticalSettings::LengthOfTimeRange:
        p->setLengthOfTimeRange(value);
        return true;

      case Property::ProductSection::StatisticalSettings::IndicatorOfUnitForTimeIncrement:
        p->setIndicatorOfUnitForTimeIncrement(value);
        return true;

      case Property::ProductSection::StatisticalSettings::TimeIncrement:
        p->setTimeIncrement(value);
        return true;
      default:
        break;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the Int64 value of the given EPS settings property. */

bool ProductDefinition::setProperty_EpsSettings(uint propertyId,Int64 value)
{
  try
  {
    EpsSettings *p = getEps();
    if (p == nullptr)
      return false;

    switch (propertyId)
    {
      case Property::ProductSection::EpsSettings::TypeOfEnsembleForecast:
        p->setTypeOfEnsembleForecast(value);
        return true;

      case Property::ProductSection::EpsSettings::PerturbationNumber:
        p->setPerturbationNumber(value);
        return true;

      case Property::ProductSection::EpsSettings::NumberOfForecastsInEnsemble:
        p->setNumberOfForecastsInEnsemble(value);
        return true;
      default:
        break;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the Int64 value of the given derived settings property. */

bool ProductDefinition::setProperty_DerivedSettings(uint propertyId,Int64 value)
{
  try
  {
    DerivedSettings *p = getDerived();
    if (p == nullptr)
      return false;

    switch (propertyId)
    {
      case Property::ProductSection::DerivedSettings::DerivedForecast:
        p->setDerivedForecast(value);
        return true;

      case Property::ProductSection::DerivedSettings::NumberOfForecastsInEnsemble:
        p->setNumberOfForecastsInEnsemble(value);
        return true;
      default:
        break;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the Int64 value of the given rectangular cluster settings property. */

bool ProductDefinition::setProperty_RectangularClusterSettings(uint propertyId,Int64 value)
{
  try
  {
    RectangularClusterSettings *p = getRectangularCluster();
    if (p == nullptr)
      return false;

    switch (propertyId)
    {
      case Property::ProductSection::RectangularClusterSettings::ClusterIdentifier:
        p->setClusterIdentifier(value);
        return true;

      case Property::ProductSection::RectangularClusterSettings::NH:
        p->setNH(value);
        return true;

      case Property::ProductSection::RectangularClusterSettings::NL:
        p->setNL(value);
        return true;

      case Property::ProductSection::RectangularClusterSettings::TotalNumberOfClusters:
        p->setTotalNumberOfClusters(value);
        return true;

      case Property::ProductSection::RectangularClusterSettings::ClusteringMethod:
        p->setClusteringMethod(value);
        return true;

      case Property::ProductSection::RectangularClusterSettings::NorthernLatitudeOfClusterDomain:
        p->setNorthernLatitudeOfClusterDomain(value);
        return true;

      case Property::ProductSection::RectangularClusterSettings::SouthernLatitudeOfClusterDomain:
        p->setSouthernLatitudeOfClusterDomain(value);
        return true;

      case Property::ProductSection::RectangularClusterSettings::EasternLongitudeOfClusterDomain:
        p->setEasternLongitudeOfClusterDomain(value);
        return true;

      case Property::ProductSection::RectangularClusterSettings::WesternLongitudeOfClusterDomain:
        p->setWesternLongitudeOfClusterDomain(value);
        return true;

      case Property::ProductSection::RectangularClusterSettings::NumberOfForecastsInTheCluster:
        p->setNumberOfForecastsInTheCluster(value);
        return true;

      case Property::ProductSection::RectangularClusterSettings::ScaleFactorOfStandardDeviation:
        p->setScaleFactorOfStandardDeviation(value);
        return true;

      case Property::ProductSection::RectangularClusterSettings::ScaledValueOfStandardDeviation:
        p->setScaledValueOfStandardDeviation(value);
        return true;

      case Property::ProductSection::RectangularClusterSettings::ScaleFactorOfDistanceFromEnsembleMean:
        p->setScaleFactorOfDistanceFromEnsembleMean(value);
        return true;

      case Property::ProductSection::RectangularClusterSettings::ScaledValueOfDistanceFromEnsembleMean:
        p->setScaledValueOfDistanceFromEnsembleMean(value);
        return true;
      default:
        break;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the Int64 value of the given probability settings property. */

bool ProductDefinition::setProperty_ProbabilitySettings(uint propertyId,Int64 value)
{
  try
  {
    ProbabilitySettings *p = getProbability();
    if (p == nullptr)
      return false;

    switch (propertyId)
    {
      case Property::ProductSection::ProbabilitySettings::ForecastProbabilityNumber:
        p->setForecastProbabilityNumber(value);
        return true;

      case Property::ProductSection::ProbabilitySettings::TotalNumberOfForecastProbabilities:
        p->setTotalNumberOfForecastProbabilities(value);
        return true;

      case Property::ProductSection::ProbabilitySettings::ProbabilityType:
        p->setProbabilityType(value);
        return true;

      case Property::ProductSection::ProbabilitySettings::ScaleFactorOfLowerLimit:
        p->setScaleFactorOfLowerLimit(value);
        return true;

      case Property::ProductSection::ProbabilitySettings::ScaledValueOfLowerLimit:
        p->setScaledValueOfLowerLimit(value);
        return true;

      case Property::ProductSection::ProbabilitySettings::ScaleFactorOfUpperLimit:
        p->setScaleFactorOfUpperLimit(value);
        return true;

      case Property::ProductSection::ProbabilitySettings::ScaledValueOfUpperLimit:
        p->setScaledValueOfUpperLimit(value);
        return true;
      default:
        break;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the Int64 value of the given percentile settings property. */

bool ProductDefinition::setProperty_PercentileSettings(uint propertyId,Int64 value)
{
  try
  {
    PercentileSettings *p = getPercentile();
    if (p == nullptr)
      return false;

    switch (propertyId)
    {
      case Property::ProductSection::PercentileSettings::PercentileValue:
        p->setPercentileValue(value);
        return true;
      default:
        break;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the Int64 value of the given categorical settings property. */

bool ProductDefinition::setProperty_CategoricalSettings(uint propertyId,Int64 value)
{
  try
  {
    CategoricalSettings *p = getCategorical();
    if (p == nullptr)
      return false;

    switch (propertyId)
    {
      case Property::ProductSection::CategoricalSettings::NumberOfCategories:
        p->setNumberOfCategories(value);
        return true;

      case Property::ProductSection::CategoricalSettings::CategoryType:
        p->setCategoryType(value);
        return true;

      case Property::ProductSection::CategoricalSettings::CodeFigure:
        p->setCodeFigure(value);
        return true;

      case Property::ProductSection::CategoricalSettings::ScaleFactorOfLowerLimit:
        p->setScaleFactorOfLowerLimit(value);
        return true;

      case Property::ProductSection::CategoricalSettings::ScaledValueOfLowerLimit:
        p->setScaledValueOfLowerLimit(value);
        return true;

      case Property::ProductSection::CategoricalSettings::ScaleFactorOfUpperLimit:
        p->setScaleFactorOfUpperLimit(value);
        return true;

      case Property::ProductSection::CategoricalSettings::ScaledValueOfUpperLimit:
        p->setScaledValueOfUpperLimit(value);
        return true;
      default:
        break;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method collects the attributeList details related to the product definition. */

void ProductDefinition::getAttributeList(const std::string& prefix,T::AttributeList& attributeList) const
{
}





/*! \brief The method returns true if the named attribute matches the given value. */

bool ProductDefinition::hasAttributeValue(const char * /*attributeName*/, const char * /*attributeValue*/) const
{
  return false;
}





/*! \brief The method returns the value of the named product definition attribute. */

bool ProductDefinition::getAttributeValue(const char * /*attributeName*/, std::string& /*attributeValue*/) const
{
  return false;
}





/*! \brief The method returns the product definition template number. */

uint ProductDefinition::getTemplateNumber() const
{
  throw Fmi::Exception(BCP,"Not implemented!");
}





/*! \brief The method returns the GRIB parameter category. */

const T::UInt8_opt ProductDefinition::getGribParameterCategory() const
{
  try
  {
    T::UInt8_opt val(0);
    const ParameterSettings *p = getParameter();
    if (p != nullptr)
      return p->getParameterCategory();

    const PostprocSettings *pp = getPostproc();
    if (pp != nullptr)
      return pp->getParameterCategory();

    return val;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief The method returns the GRIB parameter number. */

const T::UInt8_opt ProductDefinition::getGribParameterNumber() const
{
  try
  {
    T::UInt8_opt val(0);
    const ParameterSettings *p = getParameter();
    if (p != nullptr)
      return p->getParameterNumber();

    const PostprocSettings *pp = getPostproc();
    if (pp != nullptr)
      return pp->getParameterNumber();

    return val;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief The method returns the generating process identifier. */

T::UInt8_opt ProductDefinition::getGeneratingProcessIdentifier() const
{
  try
  {
    T::UInt8_opt val(0);
    const ParameterSettings *p = getParameter();
    if (p != nullptr)
      return p->getGeneratingProcessIdentifier();

    const PostprocSettings *pp = getPostproc();
    if (pp != nullptr)
      return pp->getGeneratingProcessIdentifier();

    return val;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}




/*! \brief The method returns the start time of the current forecast data. In some cases
    the reference time is needed for calculating the actual forecast time.

        \param referenceTime  The possible reference time.
        \return               The forecast time.
*/

T::TimeString ProductDefinition::getForecastTime(T::TimeString referenceTime) const
{
  try
  {
    std::string t1;
    std::string t2;

    const ParameterSettings *p = getParameter();
    const PostprocSettings *pp = nullptr;
    if (p != nullptr)
    {
      t1 = countForecastStartTime(referenceTime,*p);
    }
    else
    {
      pp = getPostproc();
      if (pp != nullptr)
        t1 = countForecastStartTime(referenceTime,*pp);
    }

    StatisticalSettings *s = getStatistical();
    if (s != nullptr)
    {
      t2 = countForecastEndTime(*s);
      if (t2 > t1)
        return t2;
    }

    if (p != nullptr ||  pp != nullptr)
      return t1;

    return referenceTime;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}




/*! \brief The method returns the parameter level.

         \return   The parameter level.
*/


T::ParamLevel ProductDefinition::getGribParameterLevel() const
{
  try
  {
    auto *horizontal = getHorizontal();
    if (horizontal && horizontal->getScaledValueOfFirstFixedSurface())
      return *horizontal->getScaledValueOfFirstFixedSurface(); // * std::pow(10.0,*mHorizontal.getScaleFactorOfFirstFixedSurface());

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief The method returns the type of the parameter level.

         \return   The parameter level type (= enum value).
*/


T::ParamLevelId ProductDefinition::getGribParameterLevelId() const
{
  try
  {
    auto *horizontal = getHorizontal();
    if (horizontal->getTypeOfFirstFixedSurface())
      return *horizontal->getTypeOfFirstFixedSurface();

    if (horizontal->getTypeOfSecondFixedSurface())
      return *horizontal->getTypeOfSecondFixedSurface();

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief The method computes the forecast start time from parameter settings. */

T::TimeString ProductDefinition::countForecastStartTime(const T::TimeString& referenceTime,const ParameterSettings& parameter) const
{
  try
  {
    T::TimeStamp refTime = toTimeStamp(referenceTime);
    T::TimeStamp tt = refTime;

    auto forecastTimeP = parameter.getForecastTime();
    if (!forecastTimeP)
    {
      throw Fmi::Exception(BCP, "The 'parameter.forecastTime' value not defined!");
    }

    auto indicator = parameter.getIndicatorOfUnitOfTimeRange();
    if (!indicator)
      throw Fmi::Exception(BCP, "The 'parameter.indicatorOfUnitOfTimeRange' value not defined!");

    // The forecast time comes from the message, compute in 64 bits and reject absurd values
    const int ft = *forecastTimeP;
    std::int64_t forecastTime = ft;
    if (forecastTime < 0)
      forecastTime = -forecastTime;

    std::int64_t unitSeconds = 0;
    switch (*indicator)
    {
      case 0:   unitSeconds = 60; break;          //  m Minute
      case 1:   unitSeconds = 3600; break;        //  h Hour
      case 2:   unitSeconds = 24 * 3600; break;   //  D Day
      case 3:   //  M Month
      case 4:   //  Y Year
      case 5:   //  10Y Decade (10 years)
      case 6:   //  30Y Normal (30 years)
      case 7:   //  C Century (100 years)
        throw Fmi::Exception(BCP, "Not implemented!");
      case 10:  unitSeconds = 3 * 3600; break;    //  3h 3 hours
      case 11:  unitSeconds = 6 * 3600; break;    //  6h 6 hours
      case 12:  unitSeconds = 12 * 3600; break;   //  12h 12 hours
      case 13:  unitSeconds = 1; break;           //  s Second
      default:
        break;
    }

    const std::int64_t totalSeconds = forecastTime * unitSeconds;
    if (totalSeconds > 200LL * 366 * 24 * 3600)
      throw Fmi::Exception(BCP, "The forecast time is out of range!");

    Fmi::TimeDuration dt(static_cast<int>(totalSeconds / 3600),
                         static_cast<int>((totalSeconds % 3600) / 60),
                         static_cast<int>(totalSeconds % 60));

    if (ft >= 0)
      tt = refTime + dt;
    else
      tt = refTime - dt;

    return toString(tt);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief The method computes the forecast start time from postprocessing settings. */

T::TimeString ProductDefinition::countForecastStartTime(const T::TimeString& referenceTime,const PostprocSettings& parameter) const
{
  try
  {
    T::TimeStamp refTime = toTimeStamp(referenceTime);
    T::TimeStamp tt = refTime;

    auto forecastTimeP = parameter.getForecastTime();
    if (!forecastTimeP)
    {
      throw Fmi::Exception(BCP, "The 'parameter.forecastTime' value not defined!");
    }

    auto indicator = parameter.getIndicatorOfUnitOfTimeRange();
    if (!indicator)
      throw Fmi::Exception(BCP, "The 'parameter.indicatorOfUnitOfTimeRange' value not defined!");

    int ft = *forecastTimeP;
    int forecastTime = ft;
    if (ft < 0)
      forecastTime = -ft;

    Fmi::TimeDuration dt;

    switch (*indicator)
    {
      case 0: // m Minute
        dt = Fmi::TimeDuration(0,forecastTime,0);
        break;

      case 1: //  h Hour
        dt = Fmi::TimeDuration(forecastTime,0,0);
        break;

      case 2: //  D Day
        dt = Fmi::TimeDuration(24*forecastTime,0,0);
        break;

      case 3: //  M Month
      case 4: //  Y Year
      case 5: //  10Y Decade (10 years)
      case 6: //  30Y Normal (30 years)
      case 7: //  C Century (100 years)
        throw Fmi::Exception(BCP, "Not implemented!");

      case 10: //  3h 3 hours
        dt = Fmi::TimeDuration(3*forecastTime,0,0);
        break;

      case 11: //  6h 6 hours
        dt = Fmi::TimeDuration(6*forecastTime,0,0);
        break;

      case 12: //  12h 12 hours
        dt = Fmi::TimeDuration(12*forecastTime,0,0);
        break;

      case 13: //  s Second
        dt = Fmi::TimeDuration(0,0,forecastTime);
        break;
      default:
        break;
    }

    if (ft >= 0)
      tt = refTime + dt;
    else
      tt = refTime - dt;

    return toString(tt);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief The method computes the forecast end time from statistical settings. */

T::TimeString ProductDefinition::countForecastEndTime(const StatisticalSettings& stat) const
{
  try
  {
    return toString(
        T::TimeStamp(Fmi::Date(
        *stat.getYearOfEndOfOverallTimeInterval(),
        *stat.getMonthOfEndOfOverallTimeInterval(),
        *stat.getDayOfEndOfOverallTimeInterval()),
        Fmi::TimeDuration(
            *stat.getHourOfEndOfOverallTimeInterval(),
            *stat.getMinuteOfEndOfOverallTimeInterval(),
            *stat.getSecondOfEndOfOverallTimeInterval())));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief The method returns the horizontal settings if available. */

HorizontalSettings* ProductDefinition::getHorizontal() const
{
  // The method is possible implemented in a child class.
  return nullptr;
}





/*! \brief The method returns the parameter settings if available. */

ParameterSettings*  ProductDefinition::getParameter() const
{
  // The method is possible implemented in a child class.
  return nullptr;
}




/*! \brief The method returns the statistical settings if available. */

StatisticalSettings* ProductDefinition::getStatistical() const
{
  // The method is possible implemented in a child class.
  return nullptr;
}





/*! \brief The method returns the EPS settings if available. */

EpsSettings* ProductDefinition::getEps() const
{
  // The method is possible implemented in a child class.
  return nullptr;
}





/*! \brief The method returns the derived settings if available. */

DerivedSettings* ProductDefinition::getDerived() const
{
  // The method is possible implemented in a child class.
  return nullptr;
}





/*! \brief The method returns the rectangular cluster settings if available. */

RectangularClusterSettings* ProductDefinition::getRectangularCluster() const
{
  // The method is possible implemented in a child class.
  return nullptr;
}





/*! \brief The method returns the probability settings if available. */

ProbabilitySettings* ProductDefinition::getProbability() const
{
  // The method is possible implemented in a child class.
  return nullptr;
}





/*! \brief The method returns the percentile settings if available. */

PercentileSettings* ProductDefinition::getPercentile() const
{
  // The method is possible implemented in a child class.
  return nullptr;
}





/*! \brief The method returns the categorical settings if available. */

CategoricalSettings* ProductDefinition::getCategorical() const
{
  // The method is possible implemented in a child class.
  return nullptr;
}





/*! \brief The method returns the postprocessing settings if available. */

PostprocSettings* ProductDefinition::getPostproc() const
{
  // The method is possible implemented in a child class.
  return nullptr;
}





/*! \brief The method prints the content of the current object into the given stream.

        \param stream      The output stream.
        \param level        The print level (used when printing multi-level structures).
        \param optionFlags  The printing options expressed in flag-bits.
*/

void ProductDefinition::print(std::ostream& /*stream*/,uint /*level*/,uint /*optionFlags*/) const
{
  throw Fmi::Exception(BCP,"Not implemented!");
}


}  // namespace GRIB2
}  // namespace SmartMet
