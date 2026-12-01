#include "SubsetFromSelectionPlugin.h"
#include "SubsetFromSelectionTransformationDialogs.h"

#include <QDebug>

#include <numeric>
#include <random>
#include <unordered_map>
#include <vector>

Q_PLUGIN_METADATA(IID "studio.manivault.SubsetFromSelectionPlugin")

const QMap<SubsetFromSelectionPlugin::Type, QString> SubsetFromSelectionPlugin::types = {
    { SubsetFromSelectionPlugin::Type::Simple, "Create subset" },
    { SubsetFromSelectionPlugin::Type::Extended, "Create subset with extended options" }
};

SubsetFromSelectionPlugin::SubsetFromSelectionPlugin(const mv::plugin::PluginFactory* factory) :
    TransformationPlugin(factory),
    _type(Type::Simple)
{
}

void SubsetFromSelectionPlugin::transform()
{
    if (getInputDatasets().isEmpty())
        return;

    switch (_type)
    {
        case Type::Simple:
        {
            for (auto& points : getInputDatasets())
            {
                if (!points.isValid())
                    continue;

                const auto selectedIndices = points->getSelectionIndices();
                if (selectedIndices.empty())
                {
                    qWarning() << "No points selected for dataset:" + points->getGuiName();
                    continue;
                }

                auto& datasetTask = points->getTask();
                datasetTask.setName("Transforming");
                datasetTask.setRunning();
                datasetTask.setProgressDescription(QString("%1 transformation").arg(getTypeName(_type)));
                datasetTask.setProgress(0.0f);
                points->setLocked(true);

                points->createSubsetFromSelection(points->getGuiName() + "_Subset", points);
                points.setProperty("Last transformed by", getName());

                points->setLocked(false);
                datasetTask.setProgress(1.0f);
                datasetTask.setFinished();
            }
            break;
        }

        case Type::Extended:
        {
            TransformationDialog dialog;
            if (dialog.exec() != QDialog::Accepted)
                return;

            const auto options = dialog.getOptions();
            for (mv::Dataset<Points> points : getInputDatasets())
            {
                if (!points.isValid())
                    continue;

                const auto selectedIndices = points->getSelectionIndices();
                if (selectedIndices.empty())
                {
                    qWarning() << "No points selected for dataset: " + points->getGuiName();
                    continue;
                }

                auto& datasetTask = points->getTask();
                datasetTask.setName("Transforming");
                datasetTask.setRunning();
                datasetTask.setProgressDescription(QString("%1 transformation").arg(getTypeName(_type)));
                datasetTask.setProgress(0.0f);
                points->setLocked(true);

                if (options.includeChildren)
                {
                    createSubsetWithChildren(points);
                }
                else if (options.createSubsetAsChild)
                {
                    points->createSubsetFromSelection(points->getGuiName() + "_Subset", points);
                }
                else
                {
                    points->createSubsetFromSelection(points->getGuiName() + "_Subset");
                }

                points.setProperty("Last transformed by", getName());
                points->setLocked(false);
                datasetTask.setProgress(1.0f);
                datasetTask.setFinished();
            }
            break;
        }

        default:
            break;
    }
}

void SubsetFromSelectionPlugin::createSubsetWithChildren(mv::Dataset<Points>& inputPointsDataset)
{
    if (!inputPointsDataset.isValid())
    {
        qWarning() << "Invalid input dataset for SubsetFromSelectionPlugin";
        return;
    }

    const auto childDatasets = inputPointsDataset->getChildren();
    const int numDimensions = inputPointsDataset->getNumDimensions();
    const auto dimensionNames = inputPointsDataset->getDimensionNames();
    const auto selectionIndices = inputPointsDataset->getSelectionIndices();
    if (selectionIndices.empty())
    {
        qWarning() << "No points selected for dataset: " + inputPointsDataset->getGuiName();
        return;
    }

    std::vector<int> dimensionIndices(numDimensions);
    std::iota(dimensionIndices.begin(), dimensionIndices.end(), 0);

    // Build the selected parent points first; derived children use it as their parent.
    const QString subsetName = inputPointsDataset->getGuiName() + "_Subset";
    mv::Dataset<Points> subsetPointsDataset = mv::data().createDataset("Points", subsetName);
    mv::events().notifyDatasetAdded(subsetPointsDataset);

    std::vector<float> subsetPointsData(selectionIndices.size() * numDimensions);
    inputPointsDataset->populateDataForDimensions(subsetPointsData, dimensionIndices, selectionIndices);
    subsetPointsDataset->setData(subsetPointsData.data(), selectionIndices.size(), numDimensions);
    subsetPointsDataset->setDimensionNames(dimensionNames);

    mv::Datasets datasetsToNotify { subsetPointsDataset };

    // Map each original selected row to the row it occupies in the subset.
    std::unordered_map<int, int> subsetIndexByOriginalIndex;
    for (int subsetIndex = 0; subsetIndex < selectionIndices.size(); ++subsetIndex)
        subsetIndexByOriginalIndex.insert({ selectionIndices[subsetIndex], subsetIndex });

    for (const mv::Dataset<Clusters>& child : childDatasets)
    {
        if (child->getDataType() == PointType)
        {
            mv::Dataset<Points> fullChildPoints = child->getFullDataset<Points>();
            if (!fullChildPoints.isValid())
                continue;

            fullChildPoints->setLocked(true);
            mv::Dataset<Points> subsetChildPoints = mv::data().createDerivedDataset(child->getGuiName(), subsetPointsDataset);
            mv::events().notifyDatasetAdded(subsetChildPoints);

            const int childNumDimensions = fullChildPoints->getNumDimensions();
            std::vector<int> childDimensionIndices(childNumDimensions);
            std::iota(childDimensionIndices.begin(), childDimensionIndices.end(), 0);

            std::vector<float> childPointsData(selectionIndices.size() * childNumDimensions);
            fullChildPoints->populateDataForDimensions(childPointsData, childDimensionIndices, selectionIndices);
            subsetChildPoints->setData(childPointsData.data(), selectionIndices.size(), childNumDimensions);
            subsetChildPoints->setDimensionNames(fullChildPoints->getDimensionNames());
            datasetsToNotify.push_back(subsetChildPoints);
            fullChildPoints->setLocked(false);
        }
        else if (child->getDataType() == ClusterType)
        {
            mv::Dataset<Clusters> fullChildClusters = child->getFullDataset<Clusters>();
            if (!fullChildClusters.isValid())
                continue;

            fullChildClusters->setLocked(true);
            mv::Dataset<Clusters> subsetChildClusters = mv::data().createDataset("Cluster", child->getGuiName(), subsetPointsDataset);
            mv::events().notifyDatasetAdded(subsetChildClusters);

            // Keep only selected members in each cluster and translate their row indices.
            for (const auto& cluster : fullChildClusters->getClusters())
            {
                std::vector<std::seed_seq::result_type> remappedIndices;
                for (const int originalIndex : cluster.getIndices())
                {
                    if (const auto selected = subsetIndexByOriginalIndex.find(originalIndex); selected != subsetIndexByOriginalIndex.end())
                        remappedIndices.push_back(selected->second);
                }

                auto remappedCluster = cluster;
                remappedCluster.setIndices(remappedIndices);
                if (remappedCluster.getIndices().empty())
                    continue;

                subsetChildClusters->addCluster(remappedCluster);
            }

            datasetsToNotify.push_back(subsetChildClusters);
            fullChildClusters->setLocked(false);
        }
    }

    // Notify only after all parent and child data has been populated.
    for (const auto& dataset : datasetsToNotify)
        mv::events().notifyDatasetDataChanged(dataset);
}

SubsetFromSelectionPlugin::Type SubsetFromSelectionPlugin::getType() const
{
    return _type;
}

void SubsetFromSelectionPlugin::setType(const Type& type)
{
    if (type == _type)
        return;

    _type = type;
}

QString SubsetFromSelectionPlugin::getTypeName(const Type& type)
{
    return types[type];
}

SubsetFromSelectionPluginFactory::SubsetFromSelectionPluginFactory()
{
    getPluginMetadata().setDescription("SubsetFromSelectionPlugin");
    getPluginMetadata().setSummary("This plugin creates a subset from a point dataset.");
    getPluginMetadata().setCopyrightHolder({ "BioVault (Biomedical Visual Analytics Unit LUMC - TU Delft)" });
    getPluginMetadata().setAuthors({});
    getPluginMetadata().setOrganizations({
        { "LUMC", "Leiden University Medical Center", "https://www.lumc.nl/en/" },
        { "TU Delft", "Delft university of technology", "https://www.tudelft.nl/" }
    });
    getPluginMetadata().setLicenseText("This plugin is distributed under the [LGPL v3.0](https://www.gnu.org/licenses/lgpl-3.0.en.html) license.");
}

SubsetFromSelectionPlugin* SubsetFromSelectionPluginFactory::produce()
{
    return new SubsetFromSelectionPlugin(this);
}

mv::DataTypes SubsetFromSelectionPluginFactory::supportedDataTypes() const
{
    mv::DataTypes supportedTypes;
    supportedTypes.append(PointType);
    return supportedTypes;
}

mv::gui::PluginTriggerActions SubsetFromSelectionPluginFactory::getPluginTriggerActions(const mv::Datasets& datasets) const
{
    mv::gui::PluginTriggerActions pluginTriggerActions;
    const auto numberOfDatasets = datasets.count();

    if (mv::plugin::PluginFactory::areAllDatasetsOfTheSameType(datasets, PointType) &&
        numberOfDatasets >= 1 && datasets.first()->getDataType() == PointType)
    {
        const auto addPluginTriggerAction = [this, &pluginTriggerActions, datasets](const SubsetFromSelectionPlugin::Type& type) {
            const auto typeName = SubsetFromSelectionPlugin::getTypeName(type);
            auto* pluginTriggerAction = new mv::gui::PluginTriggerAction(
                const_cast<SubsetFromSelectionPluginFactory*>(this),
                this,
                QString("SubsetFromSelection/%1").arg(typeName),
                QString("Perform %1 data transformation").arg(typeName),
                icon(),
                [this, datasets, type](mv::gui::PluginTriggerAction&) {
                    auto* pluginInstance = dynamic_cast<SubsetFromSelectionPlugin*>(mv::plugins().requestPlugin(getKind()));
                    pluginInstance->setInputDatasets(datasets);
                    pluginInstance->setType(type);
                    pluginInstance->transform();
                });

            pluginTriggerActions << pluginTriggerAction;
        };

        addPluginTriggerAction(SubsetFromSelectionPlugin::Type::Simple);
        addPluginTriggerAction(SubsetFromSelectionPlugin::Type::Extended);
    }

    return pluginTriggerActions;
}
