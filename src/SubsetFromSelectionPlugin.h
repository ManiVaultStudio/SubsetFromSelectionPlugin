#pragma once

#include <TransformationPlugin.h>

#include <ClusterData/ClusterData.h>
#include <PointData/PointData.h>

#include <QMap>
#include <QString>

/** Creates a point dataset containing the selected points from each input dataset. */
class SubsetFromSelectionPlugin : public mv::plugin::TransformationPlugin
{
    Q_OBJECT

public:
    /** Available subset creation modes. */
    enum class Type
    {
        Simple,  /**< Create a subset of the selected points as a child of the input dataset. */
        Extended /**< Choose whether to copy child datasets and where to place the subset. */
    };

    static const QMap<Type, QString> types;

    /** Creates the transformation plugin. */
    explicit SubsetFromSelectionPlugin(const mv::plugin::PluginFactory* factory);

    ~SubsetFromSelectionPlugin() override = default;

    /** Plugin initialization is not required for this transformation. */
    void init() override
    {
    }

    /** Creates subsets from the current point selection. */
    void transform() override;

    /** Creates a selected-points subset and remaps its point and cluster children. */
    void createSubsetWithChildren(mv::Dataset<Points>& points);

    /** Returns the selected subset creation mode. */
    Type getType() const;

    /** Selects the subset creation mode. */
    void setType(const Type& type);

    /** Returns the user-facing name for a subset creation mode. */
    static QString getTypeName(const Type& type);

private:
    Type _type; /**< Current subset creation mode. */
};

/** Creates and configures SubsetFromSelectionPlugin instances. */
class SubsetFromSelectionPluginFactory : public mv::plugin::TransformationPluginFactory
{
    Q_INTERFACES(mv::plugin::TransformationPluginFactory mv::plugin::PluginFactory)
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "studio.manivault.SubsetFromSelectionPlugin" FILE "PluginInfo.json")

public:
    SubsetFromSelectionPluginFactory();

    /** Creates a plugin instance. */
    SubsetFromSelectionPlugin* produce() override;

    /** Returns the data types supported by this transformation. */
    mv::DataTypes supportedDataTypes() const override;

    /** Adds the subset actions to the point dataset context menu. */
    mv::gui::PluginTriggerActions getPluginTriggerActions(const mv::Datasets& datasets) const override;
};
